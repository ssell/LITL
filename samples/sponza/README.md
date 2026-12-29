# Sponza Sample

**NOTE: The Sponza GLB file is not provided in the repository due to its size (115MB). In order to run the sample you will need to [download](https://github.com/Ludicon/sponza-gltf/blob/main/sponza-png.glb) the model file and place it under the sample local `assets/models/ignore` directory.**

It is intended that this sample will be updated extensively in future versions as additional capabilities arrives. It will serve as a showcase for features such lighting, shadows, transparency, post-processing, etc.

## Controls

Note that free-fly controls are not activated until the user clicks into the window.

### Mouse + Keyboard

| Input        | Action                                        |
| ------------ | --------------------------------------------- |
| Mouse delta  | Look                                          |
| `W`, `Up`    | Move forward                                  |
| `S`, `Down`  | Move backward                                 |
| `A`, `Left`  | Move left                                     |
| `D`, `Right` | Move right                                    |
| `Space`, `E` | Move up                                       |
| `Q`          | Move down                                     |
| `Shift`      | Sprint                                        |
| `Escape`     | Release mouse                                 |
| `~`          | Toggle tonemaps (None, ACES, Khronos Neutral) |
| `1`          | Darken the exposure by 1/3 EV                 |
| `2`          | Brighten the exposure by 1/3 EV               |
| `3`          | Toggle deferred and forward shading           |
| `4`          | Cycle through the debug views (deferred only) |
| `5`          | Toggle the vignette                           |
| `6`          | Toggle bloom                                  |
| `7`          | Toggle temporal anti-aliasing (TAA)           |
| `8`          | Toggle ambient occlusion (deferred only)      |
| `9`          | Cycle through the lighting modes (see below)  |

The lighting modes are, in order:

1. Day
2. Night with lanterns, which cast shadows
3. Night with fireflies, 256 small moving lights
4. Night with lanterns and fireflies

### Gamepad

_Not yet implemented._

## Screenshots

### Lighting modes

**Night with lanterns and fireflies**

![Sponza at night, lit by lanterns and fireflies](media/sponza_v0p5_night_both.png)

**Night with lanterns**

![Sponza at night, lit by four lanterns that cast shadows](media/sponza_v0p5_night_lanterns.png)

**Night with fireflies**

![Sponza at night, lit by 256 small colored lights](media/sponza_v0p5_night_fireflies.png)

### Tonemaps

All three show the day mode with the default exposure of the sample (EV100 = 14.4).

**Tonemap = ACES (default)**

![Sponza by day with the ACES tonemap](media/sponza_v0p5_day_aces.png)

**Tonemap = Khronos Neutral**

![Sponza by day with the Khronos Neutral tonemap](media/sponza_v0p5_day_khronos.png)

**Tonemap = None**

![Sponza by day without a tonemap](media/sponza_v0p5_day_notonemap.png)

### G-buffer

| Base color | Normal (octahedral) | Roughness (red) and metallic (green) |
| ---------- | ------------------- | ------------------------------------ |
| ![G-buffer base color](media/sponza_v0p5_gbuffer0_basecolor.png) | ![G-buffer normals](media/sponza_v0p5_gbuffer1_normal.png) | ![G-buffer roughness and metallic](media/sponza_v0p5_gbuffer2_roughness_metallic.png) |

## Changes

* LITL v0.5:
    * The main camera uses deferred shading. Added a control to switch to forward shading.
    * Added a control to cycle through debug views, such as the G-buffer and shadow cascades.
    * The exposure controls now change the EV100 of the main camera.
    * The sun and ambient light are now in physical units (lux and nits), with a matching daylight exposure.
    * Added a control to toggle the vignette.
    * Bloom is enabled for the main camera. Added a control to toggle it.
    * TAA is enabled for the main camera. Added a control to toggle it.
    * SSAO is enabled for the main camera. Added a control to toggle it.
    * Added a control to cycle through a day and three night lighting modes. Point lights drift through the hall at night.
    * Four lanterns light the hall at night. These point lights cast shadows.
* LITL v0.4:
    * Added controls for tonemapping.
    * Added directional light source.
* LITL v0.3:
    * Added input action callbacks to control new free-fly camera.
* LITL v0.2: Sample created.