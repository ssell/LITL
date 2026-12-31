# Third-Party Dependencies

## abseil-cpp

Used for `flat_hash_map` which is employed by caches, etc. as a fast map.

* License: Apache-2.0
* Source: https://github.com/abseil/abseil-cpp
* Included via: CMake `FetchContent`

## Catch2

Used for Unit testing.

* License: BSL-1.0
* Source: https://github.com/catchorg/Catch2
* Included via: CMake `FetchContent`

## cgltf

Used for `.gltf` and `.glb` support.

* License: MIT
* Source: https://github.com/jkuhlmann/cgltf
* Included via: CMake `FetchContent`

## Dear ImGui

Used for the UI of the editor. Neither the engine nor the games use it. The version is from its docking branch.

* License: MIT
* Source: https://github.com/ocornut/imgui
* Included via: CMake `FetchContent`

## glaze

Used for various text file support including: `.json`, `.toml`, and `.beve` (binary JSON).

* License: MIT
* Source: https://github.com/stephenberry/glaze
* Included via: CMake `FetchContent`

## GLFW

Used for cross-platform window creation and window event processing.

* License: Zlib
* Source: https://github.com/glfw/glfw
* Include via: CMake `FetchContent`

## GLM

Used for general math structures and operations.

* License: MIT / Happy Bunny
* Source: https://github.com/g-truc/glm
* Included via: CMake `FetchContent`

## rapidobj

Used for importing of `.obj` mesh files.

* License: MIT
* Source: https://github.com/guybrush77/rapidobj
* Include via: CMake `FetchContent`

## SPIRV-Reflect

Used for SPIRV bytecode reflection.

* License: Apache-2.0
* Source: https://github.com/KhronosGroup/SPIRV-Reflect
* Include via: Submodule

## stb

Specifically `stb_image.h`. Used for various image format decoders: JPEG, PNG, TGA, BMP, GIF, HDR, etc.

* License: Public Domain
* Source: https://github.com/nothings/stb
* Include via: CMake `FetchContent`

## ufbx

Used for import of `.fbx` mesh files.

* License: MIT / Public Domain
* Source: https://github.com/ufbx/ufbx
* Include via: CMake `FetchContent`

## xxHash

Used for generating hash values for various data caches.

* License: BSD 2-Clause License
* Source: https://github.com/Cyan4973/xxHash
* Include via: Submodule