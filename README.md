# Banana Video

An open display driver for ArcaOS, aimed first at Intel Skylake graphics (8086:1916).

**State: version 0.7.2, early test release.** Tried on one machine only: Lenovo Miix 510-12ISK.
Read [INSTALL.md](INSTALL.md) before installing. Two builds:

- `BANANAGD.DLL`: plain. Draws into the screen the firmware set up; ArcaOS draws the pointer.
  Window dragging and scrolling are slow (they read video memory).
- `BANANAHW.DLL`: fast, with `SET BANANA_SHADOW=1`: a copy of the screen in system memory
  (fast dragging) and a pointer drawn by the Intel cursor plane, with the ArcaOS pointer shapes
  and pointer sets, and panel brightness and screen off with `bvbright`, portrait as one more screen size (switchable without a restart), an optional fixed portrait mode, smaller desktop sizes, a half turn without restarting, and (on the test machine) screen rotation that follows the tablet (screen-inverting pixels are shown black with a white edge).
  In Win-OS/2 full screen the pointer does not move; video playback works on the test machine.

No acceleration. The driver changes the screen size at a start; with the separate program ResMan/2 by
J.P.M. it can also be changed on a running desktop (see INSTALL.md). Experimental: keep a way back.

## Folders

| Folder | Content |
| --- | --- |
| `src\gradd` | the GRADD side: entry point, VMAN helpers, PCI access |
| `src\bdm` | backends: Intel Gen9 detection, and the manual framebuffer setting |
| `src\include` | headers |
| `test` | console tests; they never change the display |
| `tools` | `bvprobe` (what the driver would detect, read only), `bvbench` (drawing speed) and `bvbright` (panel brightness, screen off and half turn) `bvauto` (turns the screen when the tablet is turned; see INSTALL.md), `bvrange` (tells the mouse driver a new screen size by hand), `resman-noask.patch` (a small change for ResMan/2, see INSTALL.md), `bvrotate.cmd` (portrait or landscape at the next start) and `bvres.cmd` (screen size at the next start) |

## Build and test (on ArcaOS, Open Watcom 2)

    build.cmd
    test\runtests.cmd C:\full\path\of\the\project

Output is in `bin\`, logs in `build.log` and `bin\runtests.log`.

## Settings (CONFIG.SYS)

| Setting | Meaning |
| --- | --- |
| none | detect the framebuffer from the Intel registers |
| `SET BANANA_FB=phys,width,height,bpp,stride[,format]` | use exactly this framebuffer; no detection |
| `SET BANANA_LOG=file` | start-up notes |
| `SET BANANA_SHADOW=1` | screen copy in system memory (or a copy interval in ms, 5 to 200) |
| `SET BANANA_MODE=widthxheight` | smaller desktop, stretched by the chip (`BANANAHW`) |
| `SET BANANA_LIST=1` | offer several sizes to ArcaOS, for ResMan/2 (the Screen page showed only one on the test machine) |
| `SET BANANA_ROTATE=90` or `270` | portrait picture for the whole session (`BANANAHW` with `BANANA_SHADOW`) |
| `SET BANANA_PORTRAIT=90` or `270` | one more size in the list, the whole panel turned (needs `BANANA_SHADOW=1` and `BANANA_LIST=1`); switch to it like to any size, for example with ResMan/2 |
| `SET BANANA_BRIGHT=percent` | brightness at start-up (`BANANAHW`); change it later with `bvbright` |
| `SET BANANA_TRACE=file` | post-mortem trace of the calls |

## Licence

BSD 3-Clause. See `LICENSE` and `NOTICE`.
