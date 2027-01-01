# Face Robots - desktop version (C++ / raylib)

A window version of the game. It draws the arena, the robots and the HUD with the
original graphics from `../images/`. The game rules are the same C++ code as the
terminal version in `../cpp/src/` (`game_core.cpp`, `game_combat.cpp`,
`landscape.cpp`). Only the drawing and the input are new (`src/render_gui.cpp`,
`src/main_gui.cpp`).

The graphics library is [raylib](https://www.raylib.com/) 6.2 (MIT licence).
CMake downloads the raylib source and builds it with your compiler. You do not
need WSL, vcpkg, or system packages.

## Build in Visual Studio 2022 (Windows)

1. In the Visual Studio Installer, install the **"Desktop development with C++"**
   workload.
2. Start Visual Studio. Select **File -> Open -> Folder** and pick the
   `desktop` folder (the one with `CMakeLists.txt`), or the repository folder
   above it. Both build the same game.
3. Visual Studio reads `CMakeLists.txt` and starts CMake. The first time, it
   downloads raylib 6.2 from GitHub (Internet is needed). Wait until the output
   window says **CMake generation finished**.
4. Look at the toolbar at the top. There are two drop-down boxes next to the
   green play button: the build type (for example **x64-Debug**) and the
   startup item. Set the startup item to **facerobots.exe** (or right-click
   `facerobots.exe` in Solution Explorer and select **Set as Startup Item**).
   Select **Build -> Build All**.
5. Run the game with **Debug -> Start Without Debugging** (`Ctrl+F5`), or start
   `out\build\x64-Debug\facerobots.exe` directly.

CMake copies the `images/` folder next to `facerobots.exe`, so you can start the
program from Explorer. The program also looks in the `images/` folder of the
source repo (the folder with `CMakeLists.txt`), so it runs from Visual Studio
even when the copy is missing. If loading fails, the program prints every
folder it tried.

## Build with CMake in a terminal

```
cmake -S desktop -B build
cmake --build build
```

Windows: run `build\Release\facerobots.exe` (or `build\Debug\...`).
Linux and macOS: run `./build/facerobots`. On Linux, install the X11 and OpenGL
development packages first (for example `sudo apt install libx11-dev libxcursor-dev
libxrandr-dev libxinerama-dev libxi-dev libgl1-mesa-dev`).

## Options

```
facerobots [--seed N] [--no-enemy] [--difficulty 0..1] [--headless N]
```

- `--seed N` - start in world N (default: from the clock)
- `--no-enemy` - do not spawn enemies
- `--difficulty D` - enemy difficulty 0..1 (default 0)
- `--headless N` - run N game ticks without a window, print a status line, exit

## Controls

| Key | Action |
| --- | --- |
| WASD / arrow keys | Move (in edit mode: move the cursor). Hold to repeat. |
| Q / E | Turn the robot anticlockwise / clockwise |
| Space | Stop and toggle edit mode |
| Enter | Take the stairs / place the selected block (edit mode) |
| X | Delete the block under the cursor (edit mode) |
| 1-9, 0 | Select an inventory block (edit mode) |
| Tab | Select the next motor or spring |
| F | Fire the selected motor or spring |
| T | Test mode on/off. The enemy freezes while test mode is on; press T again to let it move |
| M | Test mode: new random shape with one or more motors |
| J | Test mode: new random shape with springs |
| B | Test mode: new random shape with a blinder |
| R | Test mode: new random shape with a scrambler |
| L | Test mode: default 3x3 shape with 1-4 ladders on its sides |
| K | Test mode: new random shape with crystal blocks |
| C | Test mode: add a few test collectables around the player |
| P | Pause |
| H or F1 | Show or hide the help panel |
| Esc | Close the help panel |
| F11 | Toggle fullscreen |
| Close the window | Quit |

## What is different from the browser game

- Each game tick lasts 0.16 s. Robots slide from the old cell to the new cell
  during the tick. Motor and spring arms slide to their far point and come
  back during the tick. A motor slides with its arm, along the body, as in the
  browser game.
- A robot turn plays in two ticks, as in the browser game. First the robot
  turns about its heart, with the face on it. Then the face spins back upright
  in the next tick. A blocked turn wobbles and turns back.
- The stairs play as in the browser game. The player spins 5 full turns
  clockwise, shrinks to a tenth of its size and slides to the stairs center
  (1.024 s, ease out). Then the arena changes, and the player spins back up to
  full size at the new stairs (1.024 s, ease out). Keys and game ticks wait
  until the player is up again.
- The camera moves smoothly and follows the drawn robot position.
- Multiplayer, saving, replays and the menu screens are not ported (same as the
  terminal version).
- The HUD text is the same information as the terminal version: message,
  objective, arena and time, speed, enemy status, inventory, help.
