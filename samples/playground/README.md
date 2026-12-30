# Playground Sample

A small scene to build and test the editor (`litl-editor`) with. It has a bit of everything that can be edited:

* A sun and three point lights with shadows
* Cubes and spheres that share one material, but each with their own values in it
* A ball that is a child of the pedestal it is on
* A camera with bloom
* `OrbitSystem`, which moves one of the lamps in a circle. It is the only gameplay

The scene is lit like dusk. Lights are in physical units, so next to a daylight sun the lamps would not be visible at all.

It only uses assets of the engine, and has no controls.

## Running

It runs as its own program (`litl-samples-playground`), or in the editor if built with `LITL_BUILD_SHARED_ENGINE`:

```
litl-editor.exe samples/playground/playground.litlproj
```
