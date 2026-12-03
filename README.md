# Derelict Station — DMET 502 Project 2 (3D World Navigation)

An explorable, abandoned space station built with **modern OpenGL 3.3 core profile** and hand-written
GLSL shaders. An astronaut explores two rooms, interacts with machinery and can trigger a horror mode.

No third-party libraries are used: the window/context is plain Win32 + WGL, GL functions are loaded
manually (`src/gl_loader.cpp`), and models/textures/sounds are loaded from external files with our own
OBJ/MTL, BMP and WAV handling.

## Build & run

**Visual Studio 2026:** open `project2graphics.slnx`, choose `Release | x64`, press **F5**.

**Command line:**

```
build.bat
bin\DerelictStation.exe
```

The game looks for the `assets\` and `shaders\` folders next to (or above) the executable.

## Controls

| Key | Action |
|---|---|
| W / S | Move forward / backward |
| A / D | Move left / right |
| Arrow keys | Turn left / right, look up / down |
| E | Interact with the nearest object (only when in range **and** facing it) |
| 1 / 2 / Tab | Switch to scene 1 / scene 2 / the other scene, at any time |
| T | **Top** view button (press again to return) |
| F | **Front** view button |
| G | **Side** view button |
| P | **Perspective** button: toggles first ↔ third person (returns to navigation from Top/Front/Side) |
| Mouse click | The four on-screen buttons can also be clicked |
| Z / X / C | Cycle the directional / point / spot light colour and intensity (includes OFF) |
| H | Toggle the horror effect |
| Esc | Quit |

Movement is time-based (3.2 m/s at any frame rate) and works in every view.

## The two scenes

Every scene uses different models, and no model is repeated in either scene. Each object is placed with its own model
matrix (translation × rotation × scale).

**Scene 1: Research & Cryo Bay** (12 models + room shell)
cryo pod, lab console, sample centrifuge, research table, server rack, lab chair, wall terminal,
medical supply crates, overhead lamp, emergency beacon, hanging cables, bay hatch.

**Scene 2: Engine & Reactor Core** (14 models + room shell)
reactor core, safety railing, energy core, coolant turbine rotor, turbine housing, blast door, control
desk, coolant pipes, power cabinet, gas tanks, alarm siren, floodlight, warning sign, tool cart.

**Player:** an astronaut model (`astronaut.obj`), visible in third person and in the Top/Front/Side views.

### Interactive objects (4 per scene, 4 animation types)

| Scene | Object | Animation | Range / view angle |
|---|---|---|---|
| 1 | Bay hatch | translation (slides open) | 3.4 m / 40° |
| 1 | Sample centrifuge | rotation (spins up) | 2.6 m / 35° |
| 1 | Cryo pod | scaling (pulses) | 3.4 m / 40° |
| 1 | Lab console | colour change (red alarm blink) | 2.8 m / 35° |
| 2 | Blast door | translation (rises) | 3.8 m / 40° |
| 2 | Coolant turbine | rotation | 4.2 m / 35° |
| 2 | Energy core | scaling (overcharge pulse) | 3.2 m / 40° |
| 2 | Control desk | colour change (amber alarm) | 2.9 m / 35° |

When **E** is pressed inside an object's range and viewing angle, the camera flies to that object's
predefined position and angle, which frames the object so it fills most of the view. The animation then plays.
Afterwards the camera returns to normal navigation and the object returns to its initial position, angle,
scale or colour. Pressing E anywhere else does nothing (a hint is shown instead).

## Lighting

All lighting is computed in `shaders/scene.frag` (Blinn-Phong, gamma-correct, fog):

- **Directional light:** cold starlight across the whole room.
- **Point light:** attached to the emergency beacon (scene 1) or the alarm siren (scene 2). It pulses
  automatically like a rotating beacon.
- **Spotlight:** comes from the overhead lamp (scene 1) or the ceiling floodlight (scene 2), with a soft cone
  edge. It follows its fixture, so it moves when the fixture swings.

Z / X / C change each light's colour and intensity. Lamp lenses glow in the colour of their light.

## Horror effect (H)

- **Camera:** continuous shake, sudden jolts and a slow sickening roll.
- **Lights:** everything dims and turns red. The point light stutters and crawls around the room, the
  spotlight sweeps erratically and the ceiling panels flicker. Fog thickens, and a vignette and film grain appear.
- **Objects animate on their own:** lamps, cables and the warning sign swing, the chair spins, the tool
  cart drifts, and the crates and pipes rattle.
- **Sound:** a horror sting plus a looping drone with heartbeat.

## Sound (bonus)

12 sound effects play through Windows MCI: footsteps, boundary/collision bump, view-button click,
light switch, four interaction sounds (slide, spin-up, energy pulse, alarm), scene switch whoosh,
horror sting, horror loop and the station's ambient hum (background).

## Project layout

```
src/            C++ source (main loop, scenes, OBJ loader, shaders, HUD, audio, GL loader)
shaders/        GLSL 330 core vertex/fragment shaders
assets/models   .obj + .mtl models
assets/textures .bmp textures (every model is textured)
assets/sounds   .wav sound effects
tools/          assetgen.cpp, which procedurally generated all assets (tools\gen_assets.bat)
```

To swap in downloaded models, place the `.obj`/`.mtl` in `assets/models` and convert their textures to
24-bit `.bmp`. Then reference them in `src/scenes.cpp`.

## Self-test

`bin\DerelictStation.exe --autotest <folder>` runs a scripted tour. It checks views, time-based movement,
boundaries, every interaction (in range, out of range, looking away, reset) and the horror toggle. It
writes screenshots and a `report.txt` to the folder.
