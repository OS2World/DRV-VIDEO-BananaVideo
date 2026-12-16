# Installing and removing Banana Video

Experimental software. A wrong video driver can leave a black screen at boot, and the only way
back is then a command prompt from the boot menu. Read "Removing it" before you start.

## Which version

| Driver | `CONFIG.SYS` | What you get |
| --- | --- | --- |
| `BANANAHW.DLL` (fast) | `SET BANANA_SHADOW=1` and `SET C1=BANANAHW` | fast dragging and scrolling; pointer drawn by the Intel chip |
| `BANANAGD.DLL` (plain) | `SET C1=BANANAGD` | simplest; ArcaOS draws the pointer; dragging and scrolling are slow |

## What you need

- Intel Skylake graphics `8086:1916`, booted through UEFI. Tried on one machine only: Lenovo
  Miix 510-12ISK.
- ArcaOS with a GRADD video driver already working (`SET GRADD_CHAINS=C1` and a `SET C1=` line).
- `bananagd.dll`, `bananahw.dll`, `bvprobe.exe` and `bvbright.exe`, from the release zip or built with `build.cmd`.

The fast version needs the automatic detection. Do not use it with `BANANA_FB`, or on a machine
where `bvprobe` does not print `DETECTED:`: it tells ArcaOS that it draws the pointer, and then
none appears.

## 1. Check the machine (changes nothing)

    bvprobe.exe

Go on only if it prints `DETECTED:` with your screen's real resolution.

## 2. Back up and copy

    copy C:\CONFIG.SYS C:\CONFIG.PREBANANA
    copy bananagd.dll C:\OS2\DLL\BANANAGD.DLL
    copy bananahw.dll C:\OS2\DLL\BANANAHW.DLL

If `C:\CONFIG.PREBANANA` already exists, keep it and use another name, so that you do not
overwrite the only copy of your original configuration. Write down your current `SET C1=` line.

A driver file that is in use cannot be overwritten. To update it, boot once with another driver.

## 3. Try it once (recommended)

In `C:\CONFIG.SYS`, replace your `SET C1=...` line with these (fast version):

    CALL=C:\OS2\CMD.EXE /C copy C:\CONFIG.PREBANANA C:\CONFIG.SYS
    SET BANANA_SHADOW=1
    SET C1=BANANAHW

The first line puts the old file back early in the boot, so the change lasts for one boot only.
If the screen stays black or the system freezes, wait two minutes, switch off, and switch on.

For a log of the start, also add `SET BANANA_LOG=C:\banana.log` before `SET C1=`. The log grows
with every program started, so remove the line afterwards.

## 4. Keep it

Once the trial has worked, put in `C:\CONFIG.SYS`, in place of your old `SET C1=` line:

    SET BANANA_SHADOW=1
    SET C1=BANANAHW

Edit with an editor that keeps the OS/2 line endings (`E.EXE`, TEDIT).

## Brightness (fast version only)

Copy `bvbright.exe` to `C:\OS2`. It asks the driver to change the panel brightness:

    bvbright            shows it
    bvbright 60         sets 60 percent (10 to 100)
    bvbright up         10 percent brighter (down: dimmer)

The screen starts at the firmware's level (full on the test machine). For another starting level
add `SET BANANA_BRIGHT=60` to `CONFIG.SYS` before `SET C1=`. The keyboard's brightness keys do
not reach ArcaOS.

## Screen off (fast version only)

`bvbright off` switches the backlight off for 10 seconds; moving the mouse ends it sooner.
Programs can do the same through export 2 of `BANANAHW.DLL` (see `src/include/bv_bright.h`). It
has the interface Doodle's Screen Saver uses for Panorama, but the screen saver has to know the
driver's name: its DPMS settings work only with an `SSDPMS.DLL` that looks for `BANANAHW`.

## Portrait mode (fast version only)

Add `SET BANANA_ROTATE=90` (or `270`, for the other way) before `SET C1=BANANAHW`, then restart;
remove the line to go back. `tools/bvrotate.cmd` does this: `bvrotate 90`, `bvrotate 0`. It
cannot change while the desktop is running. In portrait mode DIVE programs (many video players and
screen savers) draw nothing, and ArcaOS may rearrange the desktop icons.

## Portrait as one more size, and following the tablet (fast version only)

`SET BANANA_PORTRAIT=90` (or `270` for the other way), together with `SET BANANA_SHADOW=1` and
`SET BANANA_LIST=1`, adds one more size to the list: the whole panel turned (1200x1920 on a
1920x1200 panel). Switch to it and back like to any other size, without a restart: with ResMan/2
(see above) pick it in its list. DIVE programs draw nothing while it is on, and ArcaOS may
rearrange the desktop icons. `bvbright flip` (upside down) works in both directions.

`tools\bvauto.c` is a small program for tablets with an accelerometer: it turns the screen
when the tablet is turned (landscape, portrait, and both upside down). It was written for the
Lenovo Miix 510-12ISK and needs two things that are **not** part of Banana Video:

* A sensor library `MIIXACC.DLL` (GPL, from the DRV-I2C-i2c-sensors project) that answers
  `AccelOpen`, `AccelOrientation` and `AccelClose`. `bvauto` loads it at run time:
  `bvauto.exe /dll C:\path\MIIXACC.DLL /log C:\banana\auto.log`
  (add `/swap` if portrait stands on its head; `/watch` only prints what the sensor says).
  Start it in a normal window, for example from a `.cmd` file in the Startup folder, **not**
  with `detach`: after each switch `bvauto` tells the mouse driver the new screen size (the
  calls PM makes at start; `tools\bvrange.c` sends them by hand), and those calls fail with
  error 22 from a detached program. Touch and pen then follow the new size. If the touch
  driver `I2CTP.SYS` 0.0.11 or later is installed, `bvauto` also tells it how the picture is
  turned. A failed switch is tried again after a few seconds.
* ResMan/2 asks "keep this size?" for 15 seconds after every switch and undoes the change if
  nobody answers, so a program cannot use it as it is. `tools\resman-noask.patch` is a small
  change to ResMan/2's source (J.P.M., BSD 3-Clause): `/ksm-set width height 6` then switches
  without the question. Build ResMan/2 with the patch applied; the usual consent is still required.
  Use it only for programs you trust.

Try it once with a one-boot `CONFIG.SYS` first, as in step 3 above.

Known problem: ArcaOS keeps the last screen size. If the tablet is shut down while the screen is
in portrait, the next start comes up in portrait and the size list holds only that size, so
`bvauto` cannot go back to landscape. Turn the tablet to landscape before shutting down, or
start once without `SET BANANA_LIST=1`.

## Screen size (fast version only)

The driver uses the panel's full size, also when the firmware started with a smaller, stretched
picture (the test machine did that after portrait mode). For a smaller desktop, stretched to fill
the screen, add `SET BANANA_MODE=1280x800` before `SET C1=BANANAHW` and restart.
`tools/bvres.cmd` does this: `bvres 1280x800`, `bvres native`. The Screen settings page of
ArcaOS did not offer other sizes on the test machine.

## Upside down (fast version only)

`bvbright flip` turns the picture half a turn at once, and back; the chip does it, so nothing gets
slower. A restart brings the picture back the right way up.

## Changing the size on a running desktop (experimental)

ResMan/2, a separate program by J.P.M. (BSD 3-Clause; not part of Banana Video), switched sizes
without a restart with Banana Video on the test machine: 1920x1200, 1920x1080 and 1280x800, with
windows, pointer, clicks and a screen saver working.

1. Add `SET BANANA_LIST=1` before `SET C1=BANANAHW` and restart.
2. Run ResMan/2 and choose a size. It lists the sizes the driver offers.

Read ResMan/2's own documentation first. It works by changing values inside running ArcaOS system
modules, so it depends on the ArcaOS version; save your work before switching. A size chosen this
way lasts until the next restart. With the list on, ArcaOS starts with the size it last stored; if
that is ever a smaller one, remove the line, restart, and add it again.

## Known limits

- Win-OS/2 full screen: the Windows pointer is shown but does not move, although the mouse
  works (fast version only; the plain version moves it). Examined and parked: no usable pointer
  positions reach the driver from that session.
- No hardware acceleration. Banana Video itself changes the size only at a start (see ResMan/2 above for a running desktop).
- Fast version: the screen is updated about 35 to 60 times a second; pointer pixels that would invert
  the screen (the text I-beam) are black with a white edge; after a DIVE program has drawn, a
  screen capture of that area is black until the desktop redraws it.

## Removing it

From the running system: set the `SET C1=` line back to what it was (for example
`SET C1=VBE2GRAD`), remove the `SET BANANA_` lines, and restart.

From a black screen or a hang: at the start of the boot press **Alt+F1**, choose the command
prompt, and run

    copy C:\CONFIG.PREBANANA C:\CONFIG.SYS

then restart. This restores the whole file as it was on the day of the backup, so changes made to
`CONFIG.SYS` since then are lost. OS/2 `copy` takes no `/y` switch.

The DLLs can stay in `C:\OS2\DLL`; they are not loaded unless `SET C1=` names them.

## Reporting a problem

Note what you were doing and, if there is a trap screen, photograph it. If the problem repeats,
add `SET BANANA_LOG=C:\banana.log` before `SET C1=` and keep the file from the next failing boot.
