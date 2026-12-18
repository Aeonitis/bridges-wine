/*
 * MACDRV hook for DXMT (local change, not part of upstream Wine)
 *
 * DXMT's Unix library (winemetal.so) puts a Metal layer into a Wine window by looking up
 * a CrossOver-style "macdrv_functions" table in winemac.so with dlsym().  It expects the
 * window record returned by get_win_data() to start with
 * { hwnd, cocoa_window, cocoa_view, client_cocoa_view }, a layout Wine dropped in 10.x
 * (the client view now only exists through a win32u client surface).  This file exports
 * that table with a compatibility record and creates a client surface for windows that
 * have none, so that DXMT can present.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#if 0
#pragma makedep unix
#endif

#include "config.h"
#include "macdrv.h"

#include <dispatch/dispatch.h>

WINE_DEFAULT_DEBUG_CHANNEL(macdrv);

extern void OnMainThread(dispatch_block_t block);

/* The record DXMT reads: four pointers in the pre-10.x order, padded to the 120 bytes of
 * CrossOver's d3dmetal_macdrv_win_data so that readers of that layout find zeros, with the
 * real record kept in the last slot. */
struct dxmt_compat_win_data
{
    HWND                     hwnd;
    WineWindow              *cocoa_window;
    WineContentView         *cocoa_view;
    WineContentView         *client_cocoa_view;
    void                    *reserved[10];
    struct macdrv_win_data  *real;
};
C_ASSERT(sizeof(struct dxmt_compat_win_data) == 120);
C_ASSERT(offsetof(struct dxmt_compat_win_data, client_cocoa_view) == 24);

/* Client surfaces this file created because the window had no client view. */
struct dxmt_surface
{
    HWND                    hwnd;
    struct client_surface  *surface;
    WineContentView        *view;        /* the surface's cocoa view */
    WineMetalView          *metal_view;  /* DXMT's metal view in it (Wine keeps one per view) */
    unsigned int            metal_views; /* times DXMT was handed that metal view */
};

#define MAX_DXMT_SURFACES 64
static struct dxmt_surface dxmt_surfaces[MAX_DXMT_SURFACES];
static unsigned int dxmt_surface_count;
static pthread_mutex_t dxmt_mutex = PTHREAD_MUTEX_INITIALIZER;

/* returned when nothing better can be made: DXMT dereferences the record unconditionally,
 * so a NULL return would crash it; a record with no view makes its swap chain fail cleanly. */
static struct dxmt_compat_win_data dxmt_empty_record;

static void dxmt_init_display_devices(BOOL force)
{
}

static BOOL dxmt_track_surface(HWND hwnd, struct client_surface *surface, WineContentView *view)
{
    BOOL ret = FALSE;

    pthread_mutex_lock(&dxmt_mutex);
    if (dxmt_surface_count < MAX_DXMT_SURFACES)
    {
        struct dxmt_surface *entry = &dxmt_surfaces[dxmt_surface_count++];
        entry->hwnd = hwnd;
        entry->surface = surface;
        entry->view = view;
        entry->metal_view = NULL;
        entry->metal_views = 0;
        ret = TRUE;
    }
    pthread_mutex_unlock(&dxmt_mutex);
    return ret;
}

/* remove entry i; dxmt_mutex must be held */
static struct client_surface *dxmt_untrack_locked(unsigned int i)
{
    struct client_surface *surface = dxmt_surfaces[i].surface;
    dxmt_surfaces[i] = dxmt_surfaces[--dxmt_surface_count];
    return surface;
}

static struct dxmt_compat_win_data *dxmt_get_win_data(HWND hwnd)
{
    struct dxmt_compat_win_data *rec;
    struct macdrv_win_data *data;

    if (!(data = get_win_data(hwnd)))
    {
        WARN("no window data for %p\n", hwnd);
        return &dxmt_empty_record;
    }

    if (!data->client_view)
    {
        struct client_surface *surface;
        struct macdrv_client_surface *impl;

        /* don't hold win_data_mutex across the client surface creation */
        release_win_data(data);

        if (!(surface = macdrv_CreateClientSurface(hwnd, 0, FALSE)))
        {
            WARN("failed to create a client surface for %p\n", hwnd);
            return &dxmt_empty_record;
        }
        impl = impl_from_client_surface(surface);
        TRACE("created client surface %s view %p for DXMT\n", debugstr_client_surface(surface), impl->cocoa_view);
        if (!dxmt_track_surface(hwnd, surface, impl->cocoa_view))
            WARN("too many DXMT surfaces, %s will live as long as its window\n", debugstr_client_surface(surface));

        if (!(data = get_win_data(hwnd))) return &dxmt_empty_record;
    }

    if (!(rec = calloc(1, sizeof(*rec))))
    {
        release_win_data(data);
        return &dxmt_empty_record;
    }
    rec->hwnd = data->hwnd;
    rec->cocoa_window = data->cocoa_window;
    rec->cocoa_view = data->client_view;
    rec->client_cocoa_view = data->client_view;
    rec->real = data;
    TRACE("hwnd %p -> client view %p\n", hwnd, data->client_view);
    return rec;
}

static void dxmt_release_win_data(struct dxmt_compat_win_data *rec)
{
    if (!rec || rec == &dxmt_empty_record) return;
    release_win_data(rec->real);
    free(rec);
}

static WineMetalView *dxmt_view_create_metal_view(WineContentView *view, MTLDevice_id device)
{
    WineMetalView *metal_view = macdrv_view_create_metal_view(view, device);
    unsigned int i;

    if (!metal_view) return NULL;
    pthread_mutex_lock(&dxmt_mutex);
    for (i = 0; i < dxmt_surface_count; i++)
    {
        if (dxmt_surfaces[i].view != view) continue;
        dxmt_surfaces[i].metal_view = metal_view;
        dxmt_surfaces[i].metal_views++;
    }
    pthread_mutex_unlock(&dxmt_mutex);
    return metal_view;
}

static void dxmt_view_release_metal_view(WineMetalView *metal_view)
{
    struct client_surface *release = NULL;
    unsigned int i;

    macdrv_view_release_metal_view(metal_view);

    pthread_mutex_lock(&dxmt_mutex);
    for (i = 0; i < dxmt_surface_count; i++)
    {
        if (!metal_view || dxmt_surfaces[i].metal_view != metal_view) continue;
        if (dxmt_surfaces[i].metal_views) dxmt_surfaces[i].metal_views--;
        if (!dxmt_surfaces[i].metal_views) release = dxmt_untrack_locked(i);
        break;
    }
    pthread_mutex_unlock(&dxmt_mutex);

    if (release)
    {
        TRACE("releasing DXMT client surface %s\n", debugstr_client_surface(release));
        client_surface_release(release);
    }
}

/***********************************************************************
 *              dxmt_hook_window_pos_changed
 *
 * Keep the client views we created placed over the client area (win32u only updates
 * the client surfaces that OpenGL or Vulkan use), and visible again if a GDI window
 * surface hid them.
 */
void dxmt_hook_window_pos_changed(HWND hwnd)
{
    struct client_surface *surfaces[MAX_DXMT_SURFACES];
    unsigned int i, count = 0;

    pthread_mutex_lock(&dxmt_mutex);
    for (i = 0; i < dxmt_surface_count; i++)
    {
        if (dxmt_surfaces[i].surface->toplevel != hwnd && dxmt_surfaces[i].hwnd != hwnd) continue;
        client_surface_add_ref(dxmt_surfaces[i].surface);
        surfaces[count++] = dxmt_surfaces[i].surface;
    }
    pthread_mutex_unlock(&dxmt_mutex);

    for (i = 0; i < count; i++)
    {
        client_surface_present(surfaces[i]);
        client_surface_release(surfaces[i]);
    }
}

/***********************************************************************
 *              dxmt_hook_is_dxmt_view
 *
 * Whether view is a client view this file created for DXMT. surface.c then keeps it
 * visible when a GDI window surface is flushed: DXMT presents straight to the view's
 * Metal layer, so nothing would show it again (OpenGL and Vulkan re-show their view on
 * every present through client_surface_present). Called with win_data_mutex held.
 */
bool dxmt_hook_is_dxmt_view(WineContentView *view)
{
    bool ret = false;
    unsigned int i;

    if (!view) return false;
    pthread_mutex_lock(&dxmt_mutex);
    for (i = 0; i < dxmt_surface_count; i++)
        if (dxmt_surfaces[i].view == view) ret = true;
    pthread_mutex_unlock(&dxmt_mutex);
    return ret;
}

/***********************************************************************
 *              dxmt_hook_window_destroyed
 */
void dxmt_hook_window_destroyed(HWND hwnd)
{
    struct client_surface *surfaces[MAX_DXMT_SURFACES];
    unsigned int i = 0, count = 0;

    pthread_mutex_lock(&dxmt_mutex);
    while (i < dxmt_surface_count)
    {
        if (dxmt_surfaces[i].hwnd == hwnd) surfaces[count++] = dxmt_untrack_locked(i);
        else i++;
    }
    pthread_mutex_unlock(&dxmt_mutex);

    for (i = 0; i < count; i++)
    {
        TRACE("window %p destroyed, releasing DXMT client surface %s\n", hwnd, debugstr_client_surface(surfaces[i]));
        client_surface_release(surfaces[i]);
    }
}

struct dxmt_macdrv_functions
{
    void (*macdrv_init_display_devices)(BOOL);
    struct dxmt_compat_win_data *(*get_win_data)(HWND hwnd);
    void (*release_win_data)(struct dxmt_compat_win_data *data);
    WineWindow *(*macdrv_get_cocoa_window)(HWND hwnd, bool require_on_screen);
    MTLDevice_id (*macdrv_create_metal_device)(void);
    void (*macdrv_release_metal_device)(MTLDevice_id device);
    WineMetalView *(*macdrv_view_create_metal_view)(WineContentView *view, MTLDevice_id device);
    CAMetalLayer *(*macdrv_view_get_metal_layer)(WineMetalView *view);
    void (*macdrv_view_release_metal_view)(WineMetalView *view);
    void (*on_main_thread)(dispatch_block_t block);
};
C_ASSERT(sizeof(struct dxmt_macdrv_functions) == 80);

DECLSPEC_EXPORT const struct dxmt_macdrv_functions macdrv_functions =
{
    dxmt_init_display_devices,
    dxmt_get_win_data,
    dxmt_release_win_data,
    macdrv_get_cocoa_window,
    macdrv_create_metal_device,
    macdrv_release_metal_device,
    dxmt_view_create_metal_view,
    macdrv_view_get_metal_layer,
    dxmt_view_release_metal_view,
    OnMainThread,
};
