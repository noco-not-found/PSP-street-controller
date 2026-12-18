# PSP Pad

Turns a PSP into a wired Xbox 360 controller for a Windows PC, over USB.
Nothing to install on the PC: Windows uses the Xbox driver it already has.

Made for a PSP Street (E1000) with ARK-4 on 6.60/6.61. Other PSP models with
custom firmware should work the same way.

## Put it on the PSP

1. On the PSP: Settings > USB Connection, with the cable in.
2. Copy the `PSP` folder from `copy-to-memory-stick` onto the PSP's drive and let
   it merge. You should end up with:

       PSP/GAME/PSPPad/EBOOT.PBP
       PSP/GAME/PSPPad/padusb.prx

   Both files are needed, and they must come from the same build.
3. Press circle to leave USB mode.

## Play

1. Make sure ARK-4 is active (on the Street it has to be started again after a full
   power-off).
2. Game > Memory Stick > **PSP Pad**.
3. Plug the PSP into the PC. The first time, Windows takes a few seconds.
   The PSP says **Connected**.
4. To check: press Win+R, type `joy.cpl`, and look for an Xbox 360 controller.

## Controls

| PSP | PC sees |
|---|---|
| Cross, circle, square, triangle | A, B, X, Y |
| D-pad, START, SELECT | D-pad, Start, Back |
| L, R | LB, RB (or LT, RT) |
| Nub | Left stick (or right stick, or D-pad) |
| **VOL -** held | L and R become the other pair (LT, RT) |
| **VOL +** held | The nub becomes the other stick |
| HOME, tapped | Guide button |
| HOME + L, HOME + R | L3, R3 |
| HOME + triangle | Switch L and R: bumpers / triggers (remembered) |
| HOME + square | Switch nub: left stick / right stick / D-pad (remembered) |
| HOME + circle | PSP screen off / on, the controller keeps working |
| HOME + START, held 1 second | Quit |

Leave the nub alone for a moment when the app starts: that is when it measures the
nub's resting position.

ARK-4 has a shortcut of its own: L + R + START + DOWN together leaves any app at once.

## If something is wrong

The PSP's screen says what it is waiting for. In more detail:

**"Custom firmware is not running"**: start ARK-4, then open PSP Pad again.

**"No answer from the PC"**: usually a cable that only charges. If the PSP's normal USB
mode does not show a drive on the PC either, it is the cable or the port.

**"Windows has not picked a driver"**: choose it by hand, once.
1. Device Manager: find the new device with a warning sign (it may be called "PSP" or
   "Unknown device").
2. Right-click > Update driver > Browse my computer > Let me pick from a list.
3. **Xbox 360 Peripherals** > **Xbox 360 Controller for Windows**. Accept the warning.

**The battery goes down while playing**: turn on USB charging in ARK-4's settings.

**Anything else**: `log.txt` next to `EBOOT.PBP` on the memory stick has the history of
every start: each USB step, each question the PC asked and the answer.

Windows only: the PSP's firmware always reports Sony as the maker, and Linux and game
consoles look for Microsoft there.

## Building it yourself

Double-click `build.bat` (uses WSL and the PSP toolchain in `/usr/local/pspdev`;
`tools/install_pspdev.sh` installs that). The result goes to `copy-to-memory-stick`.

| Folder | What |
|---|---|
| `driver` | `padusb.prx`, the kernel module that is the controller |
| `app` | `EBOOT.PBP`, the app: loads the driver, draws the screen, saves settings |
| `common` | Button logic and the USB identity, shared and free of PSP code |
| `tests` | Checks that run on a PC: `./build.sh test` |
| `_old_version` | The project as it was before, untouched. Safe to delete. |
