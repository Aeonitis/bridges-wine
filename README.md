# Bridges Wine

Bridges Wine is [Wine](https://www.winehq.org) with a few patches for macOS that aren't
in an official Wine release. It is not affiliated with or endorsed by WineHQ.

The patches below sit on top of **Wine 12.0-rc2**. Each one lists its upstream status. Most were
written with AI assistance (each commit says so), which WineHQ doesn't accept as contributions,
so they stay here; the problems they fix are reported to WineHQ as bug reports where that makes
sense (see below). When upstream fixes one, its patch is dropped here on the next rebase.

## What I reported to WineHQ

I submitted these problems to WineHQ's bug tracker, with the cause and the fix described in each
report. (WineHQ doesn't accept AI-assisted code, so the reports describe the fix rather than
sending the patch.)

| Patch | What it fixes | WineHQ bug | Status |
|---|---|---|---|
| [iphlpapi: GetAdaptersAddresses without DNS servers](https://github.com/Aeonitis/bridges-wine/commit/b5356520c81) | `GetAdaptersAddresses(AF_INET)` failed when an adapter had no IPv4 DNS server (macOS keeps only three resolvers, and they may all be IPv6) | [61035](https://bugs.winehq.org/show_bug.cgi?id=61035) | Open; the patch stays here until it's fixed upstream |
| ntdll: restore the TEB GS base when a signal handler redirects into the syscall dispatchers | Every direct system call faulted on macOS (Wine 10.5 and later) | [60973](https://bugs.winehq.org/show_bug.cgi?id=60973) | Fixed upstream in Wine 12.0-rc2 by [0224cbb3a9b](https://gitlab.winehq.org/wine/wine/-/commit/0224cbb3a9b), so the patch was dropped here |

## What I didn't yet report to WineHQ

These patches fix problems I haven't submitted to WineHQ. The first two may still be reported.

| Patch | What it does | Notes |
|---|---|---|
| [server: debug registers under Rosetta](https://github.com/Aeonitis/bridges-wine/commit/77a073d0477) | Keeps DR0–DR3, DR6 and DR7 per thread under Rosetta instead of refusing them, so the rest of the thread context isn't lost | A new bug: under Rosetta, setting debug registers makes `NtSetContextThread` drop the rest of the context and breaks exception continuation. See also bug [54367](https://bugs.winehq.org/show_bug.cgi?id=54367), where the refusal came from |
| [ntdll: override the reported CPU topology](https://github.com/Aeonitis/bridges-wine/commit/d799f0f9fb9) | `WINE_CPU_TOPOLOGY` sets the CPU count Windows programs see, in the format Proton's Wine uses | An enhancement request: Wine has no setting for the CPU count programs see, and some programs stall when they see many CPUs |
| [win32u: host Vulkan portability enumeration](https://github.com/Aeonitis/bridges-wine/commit/3fc97758077) | Lets Wine's Vulkan see MoltenVK as a portability driver on macOS | Not needed: it's already upstream as Dean M Greer's open merge request [!11538](https://gitlab.winehq.org/wine/wine/-/merge_requests/11538); this is a backport of it. |
| [ntdll: Vulkan loader finds the bundle's ICD directory](https://github.com/Aeonitis/bridges-wine/commit/ea2cab62a4f) | Sets `VK_DRIVER_FILES` to `share/vulkan/icd.d` when no Vulkan driver variable is set | Probably not for upstream: it matters only for app bundles that ship MoltenVK's ICD in `share/vulkan/icd.d`. |
| [winemac.drv: window hook for DXMT](https://github.com/Aeonitis/bridges-wine/commit/4ff6e877db2) | Exports the `macdrv_functions` table that [DXMT](https://github.com/3Shain/dxmt) uses to find a window's Metal view | Probably not for upstream: the struct DXMT reads is Wine-internal, so it's a matter for DXMT rather than a Wine bug. |

The two Vulkan patches aren't needed by DXMT, which draws through Metal directly. They let Wine's own Vulkan reach MoltenVK, as Gcenx's macOS builds do, for programs and layers that use Vulkan.

## Branches

- `main`: the official release below plus the patches above.
- `dev`: work on the patches before it reaches `main`.
- `wine/<version>`, such as `wine/12.0-rc2`: official Wine releases, unchanged, to diff against
  (`git diff wine/12.0-rc2 main`).

## Licence

Wine and these patches are under the GNU LGPL 2.1 or later; see [LICENSE](LICENSE) and
[COPYING.LIB](COPYING.LIB). Wine's own README follows.

---

## INTRODUCTION

Wine is a program which allows running Microsoft Windows programs
(including Windows 3.x, Win32, and Win64 executables) on Unix.
It consists of a program loader which loads and executes a Microsoft
Windows binary, and a library (called Winelib) that implements Windows
API calls using their Unix, X11 or Mac equivalents.  The library may also
be used for porting Windows code into native Unix executables.

Wine is free software, released under the GNU LGPL; see the file
LICENSE for the details.


## QUICK START

From the top-level directory of the Wine source (which contains this file),
run:

```
./configure
make
```

Then either install Wine:

```
make install
```

Or run Wine directly from the build directory:

```
./wine notepad
```

Run programs as `wine program`. For more information and problem
resolution, read the rest of this file, the Wine man page, and
especially the wealth of information found at https://www.winehq.org.


## REQUIREMENTS

To compile and run Wine, you must have one of the following:

- Linux version 2.6.22 or later
- FreeBSD 12.4 or later
- Solaris x86 9 or later
- NetBSD-current
- macOS 10.15 or later (for x86_64), or macOS 27 (for ARM64)

As Wine requires kernel-level thread support to run, only the operating
systems mentioned above are supported.  Other operating systems which
support kernel threads may be supported in the future.

**FreeBSD info**:
  See https://wiki.freebsd.org/Wine for more information.

**Solaris info**:
  You will most likely need to build Wine with the GNU toolchain
  (gcc, gas, etc.). Warning : installing gas does *not* ensure that it
  will be used by gcc. Recompiling gcc after installing gas or
  symlinking cc, as and ld to the gnu tools is said to be necessary.

**NetBSD info**:
  Make sure you have the USER_LDT, SYSVSHM, SYSVSEM, and SYSVMSG options
  turned on in your kernel.

**macOS info**:
  You need Xcode/Xcode Command Line Tools or Apple cctools.

**Supported file systems**:
  Wine should run on most file systems. A few compatibility problems
  have also been reported using files accessed through Samba. Also,
  NTFS does not provide all the file system features needed by some
  applications.  Using a native Unix file system is recommended.

**Basic requirements**:
  You need to have the X11 development include files installed
  (called xorg-dev in Debian and libX11-devel in Red Hat).
  Of course you also need make (most likely GNU make).
  You also need flex version 2.5.33 or later and bison.

**Optional support libraries**:
  Configure will display notices when optional libraries are not found
  on your system. See https://gitlab.winehq.org/wine/wine/-/wikis/Building-Wine
  for hints about the packages you should install. On 64-bit
  platforms, you have to make sure to install the 32-bit versions of
  these libraries.


## COMPILATION

To build Wine, do:

```
./configure
make
```

This will build the program "wine" and numerous support libraries/binaries.
The program "wine" will load and run Windows executables.
The library "libwine" ("Winelib") can be used to compile and link
Windows source code under Unix.

To see compile configuration options, do `./configure --help`.

For more information, see https://gitlab.winehq.org/wine/wine/-/wikis/Building-Wine


## SETUP

Once Wine has been built correctly, you can do `make install`; this
will install the wine executable and libraries, the Wine man page, and
other needed files.

Don't forget to uninstall any conflicting previous Wine installation
first.  Try either `dpkg -r wine` or `rpm -e wine` or `make uninstall`
before installing.

Once installed, you can run the `winecfg` configuration tool. See the
Support area at https://www.winehq.org/ for configuration hints.


## RUNNING PROGRAMS

When invoking Wine, you may specify the entire path to the executable,
or a filename only.

For example, to run Notepad:

```
wine notepad            (using the search Path as specified in
wine notepad.exe         the registry to locate the file)

wine c:\\windows\\notepad.exe      (using DOS filename syntax)

wine ~/.wine/drive_c/windows/notepad.exe  (using Unix filename syntax)

wine notepad.exe readme.txt          (calling program with parameters)
```

Wine is not perfect, so some programs may crash. If that happens you
will get a crash log that you should attach to your report when filing
a bug.


## GETTING MORE INFORMATION

- **WWW**: A great deal of information about Wine is available from WineHQ at
	https://www.winehq.org/ : various Wine Guides, application database,
	bug tracking. This is probably the best starting point.

- **FAQ**: The Wine FAQ is located at https://gitlab.winehq.org/wine/wine/-/wikis/FAQ

- **Wiki**: The Wine Wiki is located at https://gitlab.winehq.org/wine/wine/-/wikis/

- **Gitlab**: Wine development is hosted at https://gitlab.winehq.org

- **Mailing lists**:
	There are several mailing lists for Wine users and developers; see
	https://gitlab.winehq.org/wine/wine/-/wikis/Forums for more
	information.

- **Bugs**: Report bugs to Wine Bugzilla at https://bugs.winehq.org
	Please search the bugzilla database to check whether your
	problem is already known or fixed before posting a bug report.

- **IRC**: Online help is available at channel `#WineHQ` on irc.libera.chat.
