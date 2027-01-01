# Covert Ops: Nuclear Dawn, PC port

A native Windows build of the PlayStation game (USA, SLUS-01151 and SLUS-01157), made from
its [decompilation](https://github.com/fmil95/nucleardawn-decomp). The game's own C and C++
is compiled for x86 and linked to a new implementation of the PlayStation libraries.
There is no PS1 CPU, GPU, GTE or memory map underneath.

You need your own images of both discs (`.cue` with its `.bin`): put them in the `disk`
folder next to the launcher, with any names. The game changes disc by itself when both are
in the same folder, and asks when it cannot find the other one. Nothing from the game is
included here.

## What there is

- The game at its original speed, with a software renderer and a Direct3D 11 one that
  draws at high resolutions.
- Fullscreen, borderless or in a window, in 4:3 (`pillarbox=0` in `nucleardawn.ini` stretches
  it), from the launcher, which also has the controls (keyboard, mouse buttons and XInput
  controllers).
- Keys that the PlayStation did not have: M goes straight to the map and back, and R reloads the
  weapon in hand from the ammunition that is carried. The middle mouse button turns to the nearest
  enemy in sight and stays on them while it is held; pressed again, it goes to the next one. They are
  "Map", "Reload" and "Target" in the launcher's controls. The inventory is on I.
- Space skips the logos at the start: one for each press, or all of them if it is held.
- F12 saves a screenshot in `screenshots`, next to the game.
- The mouse turns the view while looking around, and while looking through an opening in a door (hold
  the right button).
- Saves in `memcards`, in the format that emulators use.
- Hor+, for screens wider than 4:3: the game shows more at the sides instead of black bars.
  The menus, the movies and the locks and other puzzles seen up close stay in 4:3.
- Stable 3D, with Direct3D 11: models do not shake and textures do not bend, as the corners of
  the polygons keep the fraction of a pixel and the depth that the PlayStation dropped. Where the
  parts of a body overlap, as at the knees, the nearest one is seen. The far
  scenery outdoors, which the game places by itself, still moves by whole pixels.
- 60 FPS: the game still counts 30 steps a second, so its speed is the same, and a picture is drawn
  halfway between every two of them. FPS Limit in the launcher goes back to 30.
- The launcher shows bilinear scaling and filtering, antialiasing, Skip Intros and
  Level, but they cannot be chosen: the game does not have them yet.
- Loading is almost immediate. "Full load screens" in the launcher makes it take about as long as on the
  PlayStation: the disc is read at the speed of its drive.

Two parts of the PlayStation are still emulated, each behind an interface of its own, to be
replaced: the sound chip (`port/src/psx/spu.h`) and the memory card (`port/src/psx/card.c`).

## Building

Visual Studio 2022 (C++ desktop workload), CMake and Python 3. The decompilation
is a submodule in `decomp/`, on its `pc-port` branch, which has the port's changes.

    git clone https://github.com/fmil95/nucleardawn-pc
    cd nucleardawn-pc
    git submodule update --init
    cmake -S . -B build -A Win32
    cmake --build build --config Release

This gives `launcher.exe`, `nucleardawn.exe` and `psx.dll` in `build/bin/Release`.
Move your disc images to the empty `disk` folder there and start the launcher: it sets
the video options and starts the game. If there is no image in `disk`, it lets you
choose one elsewhere (`disc=` in `nucleardawn.ini`, a file or a folder). It is a 32-bit program because the game keeps pointers in
32-bit fields.

There are two builds:

| | |
| --- | --- |
| `--config Release` | optimized (`/O2`): the one to play |
| `--config Debug` | not optimized at all (`/Od`, what `-O0` is elsewhere), in `build/bin/Debug`: for stepping through the code |

Only Debug comes with `.pdb` and `.map` files, so only its crash reports in
`nucleardawn.log` have the names of the functions. The first line of the log says
which build ran. Both need the same C runtime.

## How the overlays work

The game's 30 overlays share addresses on the PS1. Here they are all in the executable:
`port/tools/link.py` binds every name of the decompilation by its address
(`port/tools/symbols.txt`), and `port/src/game/nd_glue.cpp` puts back the data of an overlay
and points the calls of the main program to it when the game loads it.
