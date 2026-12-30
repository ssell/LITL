# LITL Engine Rendering — Design Reference

A high-level overview of how `litl-engine` turns a scene into a frame: views, render passes, lighting, HDR output, and directional cascaded shadow maps.

This document covers the **engine** layer (`litl/engine/.../render`, `litl/engine/.../lights`, and the engine shaders in `assets/litl/shaders`). For the backend-agnostic renderer API and its Vulkan implementation (handles, pipelines, the bindless texture table, barriers), see [`renderer.md`](./renderer.md). For cameras, world matrices, and spatial queries, see [`scene.md`](./scene.md).

## Overview

Rendering is split across a handful of services and one ECS system:

- **`LightManager`** — collects the lights that are active this frame and uploads them to the GPU.
- **`ShadowManager`** — decides which shadow maps exist this frame, allocates layers for them in a shared pool texture, fits a light-space projection for each, and uploads the per-camera data the shaders sample with.
- **`CullingSystem`** (`PreRender`) — frustum-culls renderables once for every view: each camera and each shadow map.
- **`RenderManager`** — turns the culled results into `RenderView`s, uploads the per-view data, and runs the render passes in a fixed order.
- **Passes** (`PassBase`) — the graphics `RenderPass` subclasses `ShadowPass`, `DepthOnlyPass`, `GBufferPass`, `ForwardOpaquePass`, `ForwardTransparentPass`, and `CompositePass`, plus `ComputePass` subclasses for per-camera compute work. Each picks the views it cares about and processes them.

The governing idea: **everything that varies per frame is decided on the CPU before `Render` starts, and reaches the GPU as flat structs behind buffer device addresses.** Shaders get one push-constant block of addresses and never see an engine type.

---

## The frame, end to end

```
LateUpdate
    DirectionalLightSystem ──► LightManager::markActive   (deferred command, per job)
    PointLightSystem       ──► LightManager::markActive

PreRender onPreGroup  (EngineCallbacks, single-threaded, in this order)
    1. SceneManager::onPreRender     world matrices, world bounds, cameras finalized
    2. LightManager::onPreRender     drain light commands, read their world matrices, upload light buffers
    3. ShadowManager::onPreRender    allocate layers, fit cascades, build ShadowViews
    4. MaterialManager::onPreRender
    5. user pre-group callbacks

PreRender systems
    ... material systems ...
    CullingSystem                    one CullView per camera + one per ShadowView

Render
    RenderManager::onRender
        sort      → per-view entity lists (opaque by material/mesh, transparent back-to-front)
        upload    → PerFrameData, world matrices (current and previous)
        views     → create the RenderViews, acquire CameraTargets, decide which passes each view gets
        upload    → PerPassData[], InstanceData[]
        passes    → Shadow → DepthOnly → LightClusters → GBuffer → SSAO → DeferredLighting → ForwardOpaque → ForwardTransparent → TAA → Bloom → Composite
                    (all inside a "Frame" GPU timestamp scope, one nested scope per pass)
```

The order inside the `PreRender` pre-group matters:

- **Lights need finalized world matrices.** The systems that collect them run before the world matrices of the frame are calculated, so they only queue the entity. `LightManager` reads the matrices itself, after `SceneManager::onPreRender`.
- **Shadows need finalized cameras.** `ShadowManager` fits cascades to each camera's frustum, so it must run after `SceneManager::onPreRender`.
- **Culling needs shadow views.** `CullingSystem::prepare` reads `ShadowManager::getShadowViews()`, so shadow views must exist before the `PreRender` systems run.
- **Lights are gathered before shadows are built.** Directional shadows are per camera, so nothing about them is written into the light data: the link goes the other way (`ShadowRenderViewData::lightIndex`). Point light shadows are shared by all cameras, so `ShadowManager` fills in `PointLightData::shadowIndex` afterwards, with `LightManager::setPointLightShadowIndex`. That works because the light buffer is only copied to the GPU in the `Render` callback.

---

## Views

A *view* is one thing being rendered from one point of view. There are three kinds, and they flow through three structs.

### CullView → PreparedView → RenderView

| Stage | Struct | Built by | Holds |
|-------|--------|----------|-------|
| Culling | `CullView` | `CullingSystem::prepare` | frustum, camera (or null), `sourceIndex`, `CullViewType`, `wantsTransparent` |
| Layout | `PreparedView` (internal) | `RenderManager::gatherPreparedViews` | `RenderViewType`, entity spans, `viewIndex`, instance-buffer offsets, priority |
| Drawing | `RenderView` | `RenderManager::createRenderViews` | `ResolvedView`, render target, sorted entity spans, per-view buffer addresses, shadow bias |

`sourceIndex` is how a view finds its origin again. For a camera it is the camera's slot in `SceneView::getCameras()`. For a shadow view it is the index into `ShadowManager::getShadowViews()`.

### View types

| `RenderViewType` | Comes from | Drawn by | Target |
|------------------|------------|----------|--------|
| `Camera` | a camera with color enabled | GBuffer and DeferredLighting (deferred path), ForwardOpaque, ForwardTransparent, Composite | the camera's `RenderTexture` |
| `DepthOnly` | a camera whose color is disabled | DepthOnly, Composite (as a depth visualization) | the camera's `RenderTexture` depth |
| `Shadow` | a `ShadowView` | Shadow | one layer of a shadow pool texture |

A camera is culled only if it is active and has a render texture. **Views are never skipped**, even with nothing visible, because the passes are what clears their targets. A skipped camera would not show its clear color, and a skipped shadow layer would keep stale depth from an earlier frame.

### ResolvedView

`RenderView::view` is a `ResolvedView`: the view, projection, and view-projection matrices, eye position, viewport, frustum, color/depth enables, clear color, and near/far. It is built by `ResolvedView::fromCamera` or `ResolvedView::fromShadowView`, so passes never need to know whether a view came from a `Camera`. This is the only reason a shadow view can be drawn by the same `RenderPass` machinery as a camera.

A shadow view has no `RenderTexture`. Instead it sets `RenderView::depthTargetOverrideHandle` (the pool texture) and `depthTargetOverrideLayer` (its layer), and `RenderPass::resolveRenderTarget` uses those in place of the render texture's depth.

### Ordering

`writeViewData` stable-sorts the `RenderView`s by camera priority, lowest first. Shadow views have priority 0. Each pass then walks the whole list and filters by type, so pass order (not view order) decides what renders first: every shadow map is finished before any camera is drawn.

### Camera targets

Beyond its `RenderTexture` (scene color + depth), a `Camera` view may own **intermediate targets**: the G-buffer (including velocity), half-res depth, SSAO, the bloom chain and the TAA history pair. They are listed in `CameraTargetId`, defined once in the `CameraTargetDescs` table (`litl-engine/render/cameraTargets.hpp`), and owned by the `CameraTargetRegistry` inside `RenderManager`.

- **Which targets** a camera gets is decided by its `CameraFeatureFlag`s (`Deferred`, `Ssao`, `Bloom`, `Taa`) via `getTargetsForFeatures`. Disabling a feature releases its targets; a camera with no features owns none. Features are off by default and set with `Camera::enableFeature`.
- **Size** follows the camera's render texture (not its viewport), shifted by each target's `extentShift` (half-res targets round up).
- **Lifetime**: `RenderManager::onRender` calls `acquire` for each `Camera` view between `createRenderViews` and `writeViewData`, and sets `RenderView::targets`; `DepthOnly` and `Shadow` views get none. Targets of a camera that stops rendering are released after a grace period (60 frames). `ObjectPool::destroyCamera` releases them immediately.
- **G-buffer**: `GBufferTargets` lists the G-buffer targets in `SV_Target` order. The targets a `Deferred` camera owns, the attachments of the G-buffer pass, and its pipeline formats (`getGBufferRenderFormats`) all come from that list and the descriptor table, so they can't disagree.
- **Resources**: each target is an engine `Texture` in the `ObjectPool`, in the texture table, and tracked by the `RenderManager`'s `ResourceStateTracker`. A resize goes through `Texture::resize`, which keeps the table slot but swaps the underlying resource, so the registry re-tracks it.
- **TAA history**: `historyIndex` flips every frame the camera is acquired, and `historyValid` says whether the previous buffer was written last frame, which the registry only knows if `markHistoryWritten` is called. It is false after creation, resize, a skipped frame, a frame that did not write it, or `RenderManager::invalidateCameraHistory` (camera cuts). `historyViewProj` and `historyExposure` are what it was rendered with.

**TAA.** `TaaPass` (`taa.slang`) resolves cameras with `CameraFeatureFlagBits::Taa`, on either shading path. Each frame is drawn with a different offset of less than a pixel, and blended with the result of the previous frame (10% new, 90% history). `RenderManager` decides once per frame which views get it (`RenderView::hasTaa`, from `TaaPass::supportsView`). A view has none while the shader is loading or while it shows a debug view, and is then not jittered either.

- **Per-view decisions come first.** `acquireCameraTargets` decides the shading path, debug view, TAA and bloom of each view before `writeViewData` uploads its `RenderPerPassData`, because the jitter is part of those matrices.
- **Jitter** (`getTaaJitter`, 8 Halton samples) is only applied to the projection in `RenderPerPassData`, and so also to the inverse matrices there. `Camera`, `ResolvedView`, culling and shadows stay unjittered.
- **Reprojection** is one matrix (`RenderView::taa.reprojection`), from the clip space of this frame to that of the previous one. Both sides are unjittered, so a still camera maps every pixel exactly onto itself. History that was off screen is not used.
- **Exposure**: the history is already exposed, so it is multiplied by `historyExposureScale` to follow changes of the EV100.
- **`RenderView::finalColor`** is what `BloomPass` and `CompositePass` read: the scene color of the render texture, or the TAA result if there is one. Passes that draw into the scene use the render texture.
- **Which surface to follow**: the closest of the 3x3 pixels around each one, so that the smooth edge of an object moves with the object and not with the background.
- **Sampling the history** uses a Catmull-Rom filter. Bilinear would blur the image a bit more every frame that the camera moves.
- **Clipping**: history is pulled to within `CLIP_DEVIATIONS` standard deviations of the 3x3 colors around the pixel, in YCoCg. That removes most of what was in front of a surface that just came into view. Lower values leave less of a trail but shimmer more.
- **Bright pixels**: colors are weighed by `1 / (1 + luminance)` in the blend and the clipping, so that a very bright sample does not make its edge jagged again. It also makes tiny, very bright lights slightly dimmer.
- **Moving objects**: on the deferred path, the [velocity](#velocity) of the followed surface is added to the camera reprojection. Transparent, unlit and forward-shaded objects have no velocity and may still leave a faint trail, and so may moving shadows, as the surface they fall on does not move. Only the clipping helps there.
- **Uncovered surfaces**: the alpha of the history stores how fast the object at each pixel moved, in pixels per frame and without the camera. If that was a lot more than now, then the object has moved on, and the history at that pixel is dropped (`wasUncovered`). Clipping alone can miss this on coarse patterns. Nothing changes for static scenes, and the forward path has no velocity, so it only clips. The alpha of `finalColor` is therefore not an opacity.

Passes read targets through `RenderView::targets` each frame and never keep the handles. Two `Camera` views sharing one render texture would share nothing here (each camera has its own targets, sized to the whole texture); that setup is not supported once the deferred path lands.

---

## Per-frame GPU data

All engine shader inputs are reached through buffer device addresses in one push-constant block, `RenderPushConstants`:

| Field | Points to | Granularity |
|-------|-----------|-------------|
| `perFrameDataAddr` | `RenderPerFrameData` (frame, frame index, elapsed time, delta time) | per frame |
| `perPassDataAddr` | one `RenderPerPassData` | per view |
| `instanceDataAddr` | the view's `RenderInstanceData[]` (opaque or transparent run) | per view, per pass |
| `worldMatricesAddr` | every tracked entity's world matrix, indexed by GPU index | per frame |
| `materialPropertiesAddr` | the bound material's property array, in every pass (vertex shaders may read it in the depth and shadow passes too) | per draw item |
| `lightDataAddr` | `LightData` | per frame |
| `prevWorldMatricesAddr` | the same as `worldMatricesAddr`, but as of the previous frame | per frame |

`RenderPerPassData` carries the view, projection, and view-projection matrices, the eye position, and `shadowDataAddr`, the address of this camera's `ShadowRenderViewData` (see [Shadows](#shadows)). `lightClustersAddr` is that of its [light clusters](#light-clusters), or 0 if it has none. Shadow views fill the same struct from their `ShadowView`; their `shadowDataAddr` is left 0. `prevViewProjMatrix` is the unjittered view-projection matrix that the TAA history was rendered with, or that of this frame if there is no history.

Every one of these buffers is a persistent-mapped, frame-buffered (`GpuBufferingStrategy::Frame`) BDA buffer, so the CPU writes frame N+1 while the GPU reads frame N. Per-view and per-instance buffers grow on demand.

`prevWorldMatricesAddr` is what the velocity of an object is derived from (`getPreviousWorldMatrix` in `input.slang`, see [Velocity](#velocity)). Both arrays use the GPU index of the current frame, so one index fits both, and an entity without motion has the exact same matrix in each. See [`scene.md`](./scene.md) for how it is tracked and when to call `SceneView::resetMotion`.

### Instance data

`RenderInstanceData { gpuIndex, materialSlot }` maps an instance to its world matrix and its material property slot. All views share one array, laid out as each view's opaque entities followed by its transparent entities. A view's `opaqueInstanceDataAddr` and `transparentInstanceDataAddr` point into it. Shaders index it with `SV_VulkanInstanceID`, which includes the draw's `firstInstance`.

---

## Render passes

### What a pass does

Every pass derives from `PassBase` (`setup`, `destroy`, `process(RenderPassContext)`), and `RenderManager` calls `process` on each in a fixed order. There are two families: graphics `RenderPass`es, which draw entities, and `ComputePass`es, which dispatch per camera view (see [Compute passes](#compute-passes)).

Graphics passes derive from `RenderPass`, which provides the shared steps:

1. **`barrierAndBeginRender`** — resolve the view's color and depth attachments from the pass's `RenderTargetOptions`, emit the layout barriers in one batch, and begin dynamic rendering. Color and depth have separate load and store ops. Setting `colorTargets` (e.g. to `GBufferTargets`) renders into those camera targets instead of scene color, where entry N is `SV_Target` N. See [Resource states](#resource-states) for where the barriers come from.
2. **`compileRenderList`** — walk the view's sorted entities and merge consecutive entries with the same mesh, material, and index range into one `RenderPassItem` with an instance count. Because opaque entities are sorted by material then mesh, this turns most of a scene into instanced draws.
3. **`drawRenderList`** — bind each item's pipeline and mesh only when they change, re-push the push constants only when the material properties address changes, and issue one `cmdDrawIndexed` per item with `firstInstance = instanceOffset`.

Two hooks specialize a pass:

- **`resolveGraphicsPipelineHandle`** picks which pipeline variant of the material to use (see [Material variants](#material-variants)).
- **`isValidRenderPassMaterial`** filters materials out of a pass entirely (the shadow pass uses this to skip non-casters).

Push constants survive pipeline binds because every pipeline layout shares the same fixed push-constant range. If that ever changes, `drawRenderList` must re-push on every pipeline change.

### The passes

| Pass | Views | Material variant | Attachments | Load / store | Notes |
|------|-------|------------------|-------------|--------------|-------|
| `ShadowPass` | `Shadow` | `Shadow` | depth: one pool layer | clear / store | Skips materials with `castsShadows == false`. Sets depth bias per view. Afterwards transitions each written layer to shader-read. |
| `DepthOnlyPass` | `DepthOnly` | `DepthOnly` | depth: camera RT | clear / store | Opaque entities only. |
| `LightClusterPass` | `Camera`, if there are point lights | none (compute) | the light cluster buffer | every used word written | One dispatch per view that finds the point lights that reach each [cluster](#light-clusters). |
| `GBufferPass` | `Camera` on the deferred path | `GBuffer` | color: `GBufferTargets`, depth: camera RT | clear / store | Opaque and masked entities whose material supports the `GBuffer` variant; the rest are skipped. Colors clear to zero. |
| `SsaoPass` | `Camera` with `Ssao` on the deferred path, if `hasSsao` is set | none (compute) | `HalfDepth`, `SsaoRaw`, then `SsaoBlurred` as storage images | every pixel written | Three dispatches at half resolution: store the view depth of every other pixel, calculate the occlusion (GTAO), and blur away its noise. |
| `DeferredLightingPass` | `Camera` on the deferred path | none (compute) | scene color as a storage image | every pixel written | Shades the G-buffer with the same functions as `lit.slang`. Pixels without a surface get the exposed clear color. |
| `ForwardOpaquePass` | `Camera` | `Color` | color + depth: camera RT | clear / store (deferred path: load / store) | Forward path: all opaque and masked entities. Deferred path: only those without a `GBuffer` variant, such as `unlit`. |
| `ForwardTransparentPass` | `Camera` | `Color` | color + depth: camera RT | load / color store, depth read-only | Transparent entities, sorted back to front. They test against the opaque depth but never write it: depth is attached read-only, and transparent `Color` pipelines have depth writes disabled. |
| `TaaPass` | `Camera` with `Taa`, if `hasTaa` is set | none (compute) | current TAA history buffer as a storage image | every pixel written | Blends scene color with the reprojected history, following the velocity of objects on the deferred path. The result is what bloom and composite read (`finalColor`). |
| `BloomPass` | `Camera` with `Bloom`, if `hasBloom` is set | none (compute) | mips of `BloomChain` as storage images | every pixel written, then blended | Downsamples scene color into the chain and upsamples it again, one dispatch per mip. The result is in mip 0. |
| `CompositePass` | every view with a color or depth source | its own pipeline | swapchain color | clear / store | Bloom blend, tone mapping, vignette and sRGB encode for color (already exposed, see below); a linearized-depth visualization for depth-only views. Uses each camera's viewport. |

**Shading path.** Every `Camera` view takes one of two paths, stored in `RenderView::shadingPath`. `RenderManager` decides it once per frame, right after acquiring the camera targets, and the passes only read it.

- **Forward** (default): `ForwardOpaquePass` clears the targets and draws everything opaque.
- **Deferred**: `GBufferPass` → `DeferredLightingPass` → `ForwardOpaquePass` for the entities the G-buffer cannot represent. That last step tests against the G-buffer depth, and is skipped if there are none.

Transparents are drawn on top in both. A camera opts in with `enableFeature(CameraFeatureFlagBits::Deferred)`, which can be toggled at any time. It still renders forward while `DeferredLightingPass::supportsView` is false: until the lighting shader has loaded, or if the color format of its render texture cannot be a storage image (sRGB, BGRA8; logged once).

**Debug views.** `PostProcessSettings::debugView` of a camera makes `DeferredLightingPass` write one part of the surface instead of shading it: base color, normal, roughness, metallic, occlusion, emissive, linear depth, shadow cascade, SSAO (white if the view has none), velocity, or the number of point lights evaluated per pixel (black, blue, green, yellow, then red for 32 or more). See `DebugView` in `debugView.hpp`.

- They only affect cameras on the deferred path. `RenderView::debugView` is `None` for all others.
- The forward passes skip the view, so forward-only and transparent entities are not shown. The background is black.
- `CompositePass` does not tone map the view, and the shader cancels out the sRGB encode for values that are not colors. A stored roughness of 0.5 is 128 on screen.
- Linear depth goes from white at the camera to black at `DEBUG_DEPTH_RANGE` (30 units) in `deferredLighting.slang`.
- Cascades 0 to 3 are red, green, blue and yellow. Gray is beyond the last cascade, or a view without shadows.

**Skipped entities.** `isValidRenderPassMaterial` lets a pass reject a material. `compileRenderList` ends the current instance run at a rejected entity, so a draw never covers instances that belong to another material.

When there are no views at all, `RenderManager` skips the passes and just clears the swapchain.

### Compute passes

`ComputePass` runs one compute shader per qualifying camera view. A derived pass passes its shader path, entry point and required `CameraFeatureFlag`s to the constructor; the base owns the pipeline and the per-view loop:

1. **`wantsView`** — by default, `Camera` views whose `CameraTargets` include every required feature. Override to filter further.
2. **`declareResources`** — returns a span of `PassResourceUse { texture, access, stage, mip range, discard }`. The `RenderManager`'s `ResourceStateTracker` diffs these against each mip's last known state and the base emits the resulting barriers in one batch.
3. **Bind the pipeline**, then **`recordView`** — the derived pass binds its resources, pushes constants and dispatches.

Helpers for `recordView`:

- `bindTexture(cb, texture, "name"_sid, view)` binds to the compute bind point. The name must match the shader's declaration; failures are logged.
- `pushConstants(cb, ComputePushConstants<T>{ ... })` pushes the frame/pass addresses plus the pass's own arguments (`T`, matched by `ComputePushConstants<PassArgs>` in `compute.slang`). The whole block must fit the shared 128-byte range.
- `issueBarriers(context, uses)` issues barriers between the dispatches of one pass, for example when one mip is written from another. The base already does this once per view for `declareResources`.
- `dispatch2D(cb, width, height)` rounds up to whole groups using the shader's reflected `[numthreads]`. The shader still bounds-checks `SV_DispatchThreadID`.
- `resolveTextureResource(TextureHandle)` turns a camera target into the renderer handle the tracker and binds need.

The pipeline is created lazily on the first frame the shader asset is loaded, so a pass silently skips frames until then.

### Resource states

The `ResourceStateTracker` knows the layout and last access of every tracked texture. A pass says how it will use a texture (`PassResourceUse`), and the tracker emits only the barriers needed to get there from wherever the previous pass left it. No pass needs to know what ran before it.

This includes reads: the barrier after a write only covers the stage that reads first, so the first read from any other stage gets a barrier too. For example, bloom samples the final color in compute, and then the composite samples it in a fragment shader.

| Resource | Barriers |
|----------|----------|
| Render texture color and depth (scene color, scene depth) | Tracked. `RenderTexture` registers its components on create and re-registers them on resize. |
| Camera targets | Tracked. Registered by the `CameraTargetRegistry`. |
| Swapchain color and depth, shadow pool | Not tracked. Fixed `PipelineBarrier...` presets. The shadow pool ones cover fragment and compute reads, as both lighting paths sample it. |

Graphics passes declare their attachments through `barrierAndBeginRender`, compute passes through `declareResources`, and `CompositePass` declares each view's source as `Sampled`. Never issue a manual barrier on a tracked texture, or the tracked state no longer matches the GPU.

A `Clear` or `DontCare` load op discards the previous contents. Anything a later pass loads or samples must be stored: `ForwardOpaquePass` stores depth because `ForwardTransparentPass` tests against it.

### GPU timings

`RenderManager` wraps the whole frame in a `"Frame"` timestamp scope and runs every pass through `processPass`, which opens a scope named by `getPassName(PassType)`. A new pass gets a timing simply by being called through `processPass`; a pass that wants finer detail can open its own nested scopes with `Renderer::cmdBeginGpuScope` / `cmdEndGpuScope`.

Results arrive `framesInFlight` frames late (see the renderer reference). Set `EngineConfiguration::gpuTimingLogIntervalSeconds` above 0 to log one line per interval with each scope's average, for example:

```
GPU ms (average of 600 frames): Frame 1.917 | Shadow 0.615 | DepthOnly 0.054 | ForwardOpaque 1.194 | ...
```

The Sponza sample logs every 5 seconds. Code that wants the numbers directly (an overlay, a benchmark) reads `Renderer::getGpuTimings()`.

### Material variants

A `Material` owns one pipeline per `MaterialVariantType`. All but `GBuffer` are created up front:

- **`Color`** — the material's full shader set, scene attachment formats (`RGBA16_SFloat` color + swapchain depth format), and the material's blend state.
- **`DepthOnly`** — vertex stage only, no color attachments, `D32_SFloat` depth.
- **`Shadow`** — same as `DepthOnly`, plus `depthClampEnabled`, `depthBiasEnabled`, and depth bias as dynamic state. Only created when the material casts shadows.
- **`GBuffer`** — the same shader stages as `Color`, but with the `fragmentGBuffer` entry point, the G-buffer formats from `getGBufferRenderFormats`, and no blending. Created the first time `GBufferPass` asks for it.

`MaterialDescriptor::castsShadows` defaults to true and is forced to false for transparent materials. `.litlmat` files have no setting for it, so use `Material::setCastsShadows` for those. Turn it off for small objects that are drawn in large numbers, as every shadow map draws them again.

#### Supporting the deferred path

A shader opts in by defining a fragment entry point named `fragmentGBuffer` (`Material::GBufferEntryPointName`) next to its forward one. The material finds it through reflection, so nothing changes in the `.litlmat`. `Material::supportsVariant(MaterialVariantType::GBuffer)` is true if the entry point exists and the material is opaque or masked. Everything else, such as `unlit` and all transparent materials, can only be rendered forward.

The entry point fills in a `SurfaceData` and returns `packGBuffer(surface, velocity, _pc.passData)`, with the velocity from `calculateVelocity`. That needs the world-space position of the previous frame, which the vertex shader gets with `getPreviousWorldMatrix`. A shader that moves vertices itself has to apply the movement of the previous frame there too. In `lit.slang` both entry points get their surface from the same `buildSurface`, which also does the alpha masking, so the two paths cannot disagree about it.

| Target | Contents |
|--------|----------|
| `GBuffer0` | Base color, material occlusion |
| `GBuffer1` | Octahedral world-space normal |
| `GBuffer2` | Roughness, metallic, two channels reserved for the shading model and flags |
| `GBuffer3` | Emissive, already exposed |
| `Velocity` | Movement of the surface since the previous frame, see [Velocity](#velocity) |

### Scene formats and HDR

Camera render textures use the *scene* formats, `RenderManager::getSceneRenderFormats()`: `RGBA16_SFloat` color and the swapchain's depth format. Lighting is computed and stored in linear HDR. Nothing is clamped until `CompositePass`:

```
shader color ─► × exposure ─► scene color (HDR) ─► TAA ─► bloom ─► tone map ─► vignette ─► (sRGB encode, if the swapchain is not an _SRGB format) ─► swapchain
```

The defaults come from `EngineConfiguration::postProcess`, a `PostProcessSettings` (`postProcessSettings.hpp`): tone mapper, EV100, SSAO, bloom, vignette and debug view.

A camera can have its own through `CameraDescriptor::postProcess` or `Camera::setPostProcessSettings`, which can be called at any time. They replace the defaults as a whole. To change a single value, start from `RenderManager::getPostProcessSettings(camera)`, which returns whichever of the two is in use.

`RenderManager` resolves the settings of each view once per frame into `RenderView` (`exposure`, `toneMapper`, `ssao`, `bloom`, `vignette`, `debugView`, `hasBloom`) and `RenderPerPassData::exposure`.

**EV100** describes how bright the scene is that the camera is set up for, on a log2 scale: every step up is a scene twice as bright, and halves the exposure.

```
exposure = 1 / (1.2 × 2^EV100)
```

An EV100 of about -0.26 (`NeutralEV100`) is an exposure of 1. `ev100FromCamera` calculates it from an aperture, shutter time and ISO.

Lights are in physical units, so EV100 values from photography charts apply: around 15 for full sun, 5 to 8 for a lit room. The ACES and Khronos presets are set up for daylight, and `DirectionalLight` defaults to a matching 100,000 lux. The engine default stays at `NeutralEV100`, which suits unlit scenes only.

| Value | Unit | Examples |
|-------|------|----------|
| `DirectionalLight::intensity` | lux | 100,000 full sun, 1,000 overcast, 0.25 full moon |
| `PointLight::intensity` | candela | 1 candle, 65 for an 800 lumen bulb |
| `LightManager::setAmbientColor` | nits (cd/m²) | 5,000 to 15,000 daytime sky |
| Emission | nits (cd/m²) | |

Scene color is **pre-exposed**: exposure is applied by whatever writes scene color, not by `CompositePass`.

- **Shaders:** every shader that writes lit scene color passes its final linear color through `applyExposure(color, _pc.passData)` from `input.slang`, and leaves alpha alone. A custom lit shader that skips it renders far too bright in daylight.
- **Unlit materials and the clear color** are not exposed. Their colors do not depend on the lights in the scene, so they look the same at any EV100. They are still tone mapped, so a white unlit surface ends up slightly gray with ACES.
- **Blending that scales the scene:** `Multiply`, `Multiply2x` and `Screen` use the fragment color to scale scene color that is already exposed, so exposing the fragment too would apply it twice. Materials whose blend factors do this get `LITL_SC_SKIP_EXPOSURE`, which turns `applyExposure` into a no-op. `Screen` assumes colors in [0, 1], so its result does depend on when exposure is applied.
- **Render textures used as material inputs** are already exposed, and are exposed again by the camera that draws them. Give the camera that renders the texture an EV100 of `NeutralEV100` to avoid that.

The value is `RenderPerPassData::exposure`, filled per view by `RenderManager`. It comes from the EV100 of the camera, or is 1 for a camera without a render texture.

| `ToneMapper` | Behavior | Preset in `postProcessSettings.hpp` |
|--------------|----------|-----------------------------|
| `None` | `saturate` | `DefaultPostProcessNone` (exposure 1.0) |
| `ACES` | ACES fitted (RRT + ODT approximation) | `DefaultPostProcessACES` (EV100 14.44) |
| `KhronosNeutralPBR` | Khronos PBR Neutral | `DefaultPostProcessKhronos` (EV100 14.76) |

**Vignette.** `composite.slang` darkens the tone mapped color towards the corners of the camera viewport. `VignetteSettings` has it off by default, but the ACES and Khronos presets turn it on with an intensity of 0.6. It is skipped for debug views and depth-only cameras.

| `VignetteSettings` | 0 | 1 |
|---|---|---|
| `intensity` | off | corners are black |
| `smoothness` | only touches the very corners | the fade starts at the center |
| `roundness` | follows the shape of the viewport | a circle on screen |

The corners always get the full intensity, whatever the shape. `getVignetteScale` calculates the shape on the CPU from the aspect ratio of the viewport on screen, not that of the render texture.

**SSAO.** `SsaoPass` (`ssao.slang`) calculates how much of the ambient light reaches each pixel, for cameras with `CameraFeatureFlagBits::Ssao` on the deferred path. `RenderManager` decides once per frame which views get it (`RenderView::hasSsao`, from `SsaoPass::supportsView`). `DeferredLightingPass` applies it to the ambient light only, as `min(material occlusion, SSAO)`: both describe the same blocked light, so multiplying them would darken creases twice. The `Occlusion` and `Ssao` debug views show the two separately.

- **Method:** GTAO at half resolution. Each pixel looks along 2 directions, with 3 samples to each side, for the highest point that is in the way, and integrates the light that passes over it. `SsaoSettings` holds the `radius` (world units) and `intensity`.
- **Flat surfaces are exactly 1.** The result is divided by what the same directions would give without occluders, and samples are moved along the surface into the plane that is being looked at. Without these, few directions and whole-pixel samples make flat surfaces speckled and too dark.
- **Noise:** the directions are different for each pixel. They also change every frame, but only if the view has TAA to average them. It would flicker otherwise.
- **Blur:** a 5x5 blur where closer pixels count for more, and pixels on other surfaces do not count. A neighbor is on the same surface if its depth is where a flat surface would continue, which also works for floors seen at a sharp angle. `BLUR_DEPTH_TOLERANCE` in the shader trades noise against detail.
- **Upsample:** `deferredLighting.slang` blends the closest four half resolution pixels, weighted by how well their depth matches that of the full resolution pixel. This keeps the edges of objects sharp.
- **Limits:** views on the forward path, transparents and forward-only entities do not get SSAO, so the two shading paths look different while it is on. The depth buffer does not know what is off screen or behind other surfaces, nor how thick anything is. The radius is limited to 20% of the image height for nearby surfaces.

**Bloom.** `BloomSettings` holds the `intensity` and `radius`, and `CameraFeatureFlagBits::Bloom` is what turns it on for a camera. `BloomPass` leaves the blurred scene in mip 0 of the `BloomChain`, and `CompositePass` shows `lerp(scene color, bloom, intensity)`, before tone mapping. That is a blend as well: bloom spreads light without adding any, so high intensities blur the image instead of making it brighter.

- **Down:** each mip is made from the one before it with a 13 sample filter (`bloom.slang`). There is no brightness threshold. An area with an even color stays exactly that color.
- The first dispatch reads scene color. It replaces invalid values (NaN becomes black, infinity a large number), which would otherwise spread over the chain, and uses a Karis average so that a single very bright pixel does not become a flickering blob.
- **Up:** from the smallest mip back to the first, each mip becomes `lerp(mip, blurred next mip, radius)`, with a 3×3 tent filter as the blur. Because it is a blend and not a sum, the radius changes how far the glow spreads but not how bright it is.

`RenderManager` decides once per frame which views get bloom (`RenderView::hasBloom`, from `BloomPass::supportsView`), and both passes follow it. A view has none while the bloom shader is still loading, while it shows a debug view, or at an intensity of 0.

The number of `BloomChain` mips to use comes from `getBloomMipCount`: the smallest is always 8 to 15 pixels high, so the glow covers about the same part of the image at any resolution. `getBloomSmallestMipWeight` fades that mip in as the image gets taller. Without it, the glow would suddenly get twice as wide at each height where a mip is added (such as 1024).

The first downsample uses a Karis average, so single very bright pixels barely glow. The glow of a very bright light that is only a few pixels wide can still flicker as the camera moves, because the average depends on how the light lines up with the pixels. TAA runs before bloom and evens most of that out.

`CompositePass` decides at setup whether the swapchain format is sRGB. If it is, the hardware encodes on write and the shader outputs linear; otherwise the shader encodes with `linearToSRGB`.

---

## Lighting

### Directional lights

A directional light is an entity with a `DirectionalLight` component and a `Transform`:

```cpp
struct DirectionalLight
{
    color color{ colors::White };
    float intensity{ DaylightLux };
    ShadowBiasSettings shadowBias{};    // used only when overridesDepthBias is true
    bool castsShadows{ false };
    bool overridesDepthBias{ false };
};
```

The light shines along the entity's world-space forward vector. `DirectionalLightSystem` (`LateUpdate`) calls `LightManager::markActive` for every such entity. `markActive` only queues a command into a per-job vector, so the system runs in parallel safely. The direction (`toLight = -worldMatrix.forward()`) is filled in by `LightManager::onPreRender` (`createDirectionalLightData`), so that it comes from the same frame as everything else. An entity that was destroyed in between is dropped.

Lights are **rebuilt every frame** from these commands. There is no registration step: a light that stops being updated (its entity is destroyed, or loses the component) simply isn't in next frame's list.

### Point lights

A point light is an entity with a `PointLight` component and a `Transform`, and shines equally in every direction from the position of the entity:

```cpp
struct PointLight
{
    color color{ colors::White };
    float intensity{ 100.0f };          // candela
    float range{ 10.0f };               // world units (meters)
    bool castsShadows{ false };         // only the most important ones get one, see Point light shadows
};
```

It takes the same route as a directional light, through `PointLightSystem` and `createPointLightData`. Lights whose intensity or range is not a positive, finite number are dropped (`isPointLightVisible`).

The light that arrives at distance `d` follows the inverse-square law, times a window that brings it to exactly zero at `range` (`calcPointLightAttenuation`):

```
illuminance = intensity × saturate(1 − (d / range)⁴)² / max(d², 0.01²)
```

The scale of the entity does not affect the range. Point lights are not blocked by anything yet, so they shine through walls. At a daylight EV100 a household bulb is too dim to see, as it is in reality.

### Light clusters

Looping over every point light for every pixel gets slow with many lights. `LightClusterPass` (`lightClusters.slang`) therefore divides the view frustum of each camera into a grid of 16 x 9 tiles by 24 depth slices, and finds the lights that reach each of the 3,456 clusters. It runs before anything is shaded, and the deferred, forward, and transparent paths all read the result.

- **Slices:** the first ends at a view depth of 0.5 units, the last starts at 100 and has no end, and those in between grow with the distance.
- **Test:** the sphere of a light against a view-space box around the cluster. The box is a little larger than the cluster, so some clusters list a light that does not reach them. That only costs time, because the shading checks the range again.
- **Storage:** one bit per light, so 512 lights take 64 bytes per cluster and about 216 KB per camera. All cameras share one buffer, one after the other.
- **More than 512 lights:** the ones past that are evaluated for every pixel. They look the same, but are slow.
- **No clusters:** if `RenderView::lightClustersAddr` is 0, then the shaders loop over every light. This is the case until the shader has loaded, and gives the same image.

Shaders that call `shadeLights` pass it the cluster of the surface:

```hlsl
const LightClusterInputs cluster = getLightClusterInputs(input.position.xy * _pc.passData->invViewportSize, shadowInput.viewDepth, _pc.passData);
const float3 lighting = shadeLights(_pc.lightData, surface, shadowInput, cluster);
```

The buffer is written and read by the GPU in the same frame, so the pass surrounds its dispatches with `cmdBufferBarrier`. `LightClusters` in `lightClusters.hpp` and `clusters.slang` must match. The `LightCount` debug view shows how many lights each pixel evaluates.

### Light data on the GPU

`LightManager::onPreRender` drains the queued commands and uploads up to three buffers:

```cpp
struct LightData                       // what lightDataAddr points to
{
    color ambientColor;
    uint64_t directionalLightsAddr;
    uint32_t directionalLightsCount;
    uint32_t pointLightsCount;
    uint64_t pointLightsAddr;
    uint64_t padding;
};

struct DirectionalLightData            // one per active light
{
    vec4 colorIntensity;               // rgb + intensity
    vec3 toLight;
    uint32_t shadowIndex;              // currently always the null index; see ShadowRenderViewData::lightIndex
};

struct PointLightData                  // one per active light
{
    vec3 positionWS;
    float range;
    vec3 colorIntensity;               // rgb × intensity
    uint32_t shadowIndex;              // first layer in the point shadow pool, or the null index.
};
```

The light arrays are rewritten every frame. `LightData` is only rewritten when it changes (new address, new count, or `setAmbientColor`), and then for `framesInFlight` frames so every frame-buffered copy catches up.

### Shading

`lit.slang` builds a `SurfaceData` (normal, view vector, base color, roughness, metallic, occlusion, emissive) and calls `shadeLights`. The BRDF lives in `brdf.slang`:

- **`prepareBRDF`**, once per fragment: `diffuseColor = baseColor × (1 − metallic)`, `f0 = lerp(0.04, baseColor, metallic)`, `α = max(roughness², 0.002025)`, `NoV = max(|N·V|, 1e-4)`.
- **`evaluateBRDF`**, once per light: GGX/Trowbridge-Reitz D, height-correlated Smith-GGX visibility V (Heitz 2014; a cheaper Hammon 2017 approximation is also provided), Schlick F on `V·H`, and Lambert diffuse weighted by `(1 − F)`, matching the glTF mix. Returns `(diffuse + specular) × radiance × N·L`.

For each directional light, the result is multiplied by that light's shadow factor (see [Sampling](#sampling)). Shadows affect direct light only.

Point lights are added in the same function, so they work on both shading paths and on transparent objects. Each pixel only evaluates the lights of its [cluster](#light-clusters), and skips those out of range.

Ambient is **`shadeAmbient`**: `ambientColor × (diffuseColor × (1 − f0) + f0) × occlusion`. The `f0` term is a stand-in for image-based lighting, so that metals (which have no diffuse color) are not black in shadow. It is flat: it ignores roughness and view angle, and reflects no environment. There is no image-based lighting yet. Occlusion only affects ambient, never direct light. A material that uses `lit.slang` must set `occlusionFactor` (normally 1): unset properties are 0, which removes all ambient light.

`deferredLighting.slang` shades G-buffer pixels with the same `shadeLights` and `shadeAmbient`, so both paths give the same image up to the precision of the G-buffer. New lighting belongs in `lighting.slang`, not in either caller.

Emission is `emissiveMap × emissiveColor × emissiveStrength`, added after lighting. It makes a surface bright but does not light anything around it. The unit is nits (cd/m²); for glTF, `emissiveFactor × KHR_materials_emissive_strength` is taken as nits by convention. Like everything else in scene color it is scaled by the exposure, so a strength only reads as "bright" relative to the lights in the scene.

---

## Shadows

### Scope

- **Directional and point lights.** This section is about directional lights unless it says otherwise. For the other kind see [Point light shadows](#point-light-shadows). Spot shadows are planned; their allocator slot (`ShadowCasterType::Spot`) has capacity 0.
- **One shadowed directional light.** The first active light with `castsShadows` set is the one that gets shadows. Others still light the scene, unshadowed.
- **Per-camera opt-in.** A camera gets shadows when it is active, is a `CameraType::Standard` camera, and has `CameraDescriptor::shadows.enabled` set (`ShadowManager::cameraValidForShadows`). `shadows.cascadeCount` (1 to `MaxShadowCascades`, 4) sets its cascade count. Each camera gets its own cascades, fitted to its own frustum.

### The shadow pool

All directional shadow maps live in **one** texture: a `D32_SFloat` 2D array of `resolution × resolution × directionalLayers`. It is created lazily on the first frame, transitioned straight to shader-read, and registered in the bindless texture table's `Texture2DArray` sub-table (`forcedArray` keeps it an array even with one layer, so shader sampling is always the same).

Each cascade is one layer. A camera with four cascades owns four consecutive layers.

Memory is `resolution² × 4 bytes × layers`: 16 MiB per layer at 2048², so the default of 8 layers is 128 MiB. Size the layer count for the cameras and cascades you actually use, not for the constants' worst case.

### The allocator

`ShadowAllocator` hands out contiguous layer ranges from a `LayerRangeAllocator` per caster type, keyed by `ShadowKey { Entity light; CameraHandle camera; }`. Each frame:

```
beginFrame(frame)                     free ranges that were retired ≥ framesInFlight frames ago
acquire(key, type, count, frame)      for every (light, camera) that wants shadows this frame
releaseUnused(frame)                  retire every key that wasn't acquired this frame
```

- **Stable.** A key that is acquired again with the same type and layer count gets the same range back, so a camera's cascades don't move around the pool.
- **Shape change.** If the layer count changes (e.g. the camera's cascade count), the old range is retired and a new one is allocated.
- **Deferred reuse.** Retired ranges are not reused until `framesInFlight` frames later, so in-flight GPU work never sees a layer handed to a new owner.
- **Exhaustion.** If no range fits, `acquire` fails and that camera renders unshadowed this frame. There is no fallback to fewer cascades.

Keys use `CameraHandle`, not the camera's slot, because the slot changes whenever the camera list is re-sorted.

### Building the cascades

For each shadowed camera, `ShadowManager::onPreRender`:

1. **Splits.** `computeCascadeSplits` divides `[camNear, min(directionalShadowDistance, camFar)]` with the practical split scheme: `lerp(uniform, logarithmic, cascadeSplitLambda)`. `cascadeSplits[i]` is the far view distance of cascade `i`.
2. **Bounding sphere per cascade.** Perspective cameras use `sliceSpherePerspective`, which computes the slice's bounding sphere analytically from fov, aspect, and the slice depths. Orthographic cameras build the slice's corners (`sliceCornersOrthographic`) and bound those (`Sphere::fromCorners`). The radius is quantized, so it doesn't change as the camera rotates. Consecutive slices **overlap** by the cascade blend band (`CascadeBlendFraction`, 10% of the earlier cascade's depth range), so the blend region is inside both cascades.
3. **Light-space fit** (`fitDirectionalLight`):
   - eye = `center + toLight × r`, looking at the center. The up vector falls back to world forward when the light is within ~8° of vertical.
   - render projection: orthographic `[-r, r]²`, depth `[0, 2r]`.
   - **texel snapping:** the projection is offset so the world origin lands on a texel corner. The texel grid is then fixed in world space, so shadow edges don't shimmer as the camera moves.
   - cull projection: the same box with its near plane pulled back toward the light by `directionalCasterPullback`, so casters outside the box (tall geometry between the light and the receivers) are still drawn.
4. **Output.** One `ShadowView` per cascade (cull frustum, matrices, layer, bias), and one `ShadowRenderViewData` for the camera.

Casters in front of the render projection's near plane aren't clipped: the shadow pipeline's depth clamp flattens them onto the near plane, where they still occlude.

### What the shaders get

```cpp
struct ShadowRenderViewData            // one per camera slot; shadowDataAddr points at it
{
    mat4 cascadeViewProj[MaxShadowCascades];
    vec4 cascadeSplits;                // far view distance of each cascade
    vec4 cascadeNormalOffset;          // world-space normal offset per cascade (texel size × normalOffsetTexels)
    float resolution;
    float resolutionInverse;
    uint32_t shadowArrayIndex;         // texture-table index of the pool; null index = unshadowed
    uint32_t firstLayer;
    uint32_t cascadeCount;
    uint32_t lightIndex;               // which directional light this shadows
    uint32_t pointShadowArrayIndex;    // texture-table index of the point shadow pool; null index = no point light shadows
    float pointShadowResolution;
    float pointShadowNormalOffset;     // in texels
    uint32_t padding[3];
};
```

The manager uploads one array of `MaxSceneCameras` of these every frame. Cameras without shadows keep the default block, whose null `shadowArrayIndex` tells the shader to skip shadowing. That way every camera view has a valid `shadowDataAddr`.

### Culling and rendering

Each `ShadowView` becomes a `CullView` of type `Shadow` that never wants transparent entities, then a `RenderView` of type `Shadow`. `ShadowPass` renders every shadow view:

- clears and renders the view's layer through the material's `Shadow` variant, with `cmdSetDepthBias` from the view's `ShadowBiasSettings`.
- after all shadow views are drawn, transitions each written layer from depth-attachment to shader-read, before any camera pass samples it.

### Sampling

`calcDirectionalLightShadow` in `lighting.slang`, per light, per fragment:

1. **Gate.** Return 1 (lit) unless the data pointer is valid, `shadowArrayIndex` isn't null, `lightIndex` matches this light, and `cascadeCount > 0`.
2. **Cascade selection.** The first cascade whose split is beyond the fragment's view depth. Past the last split, return 1.
3. **Normal offset.** Move the lookup position along the normal by `cascadeNormalOffset[c] × (1 − N·L)`. This removes most acne without a large depth bias.
4. **Project.** `uv = clip.xy × 0.5 + 0.5` with no divide (orthographic) and no v flip (the Vulkan Y flip is already in the projection). The reference depth is `saturate(clip.z)`.
5. **Filter.** `sampleGlobalShadowTextureArray5x5`: a 5×5 tent PCF (Castaño's optimized form) built from nine bilinear `SampleCmpLevelZero` taps.
6. **Blend.** In the last `CASCADE_BLEND_FRACTION` of each cascade, also sample the next cascade and lerp. In the last cascade the blend fades toward lit, which gives a soft edge at the shadow distance.

The comparison uses `SamplerPredefines::ShadowCompare` (`DefaultSamplerIndex_ShadowCompare`): linear filtering, clamp-to-border with an opaque-black border, compare `GreaterOrEqual`. With reverse-Z, a stored 0 means "nothing in front", so anything outside the map compares as lit.

### Bias

`ShadowBiasSettings`:

| Field | Default | Meaning |
|-------|---------|---------|
| `depthBiasConstantFactor` | −1.0 | raster constant bias; negative because of reverse-Z |
| `depthBiasSlopeFactor` | −1.5 | raster slope-scaled bias; negative because of reverse-Z |
| `depthBiasClamp` | 0.0 | 0 = no clamp |
| `normalOffsetTexels` | 1.0 | receiver normal offset, in shadow-map texels |

`ShadowConfiguration::defaultDirectionalBias` applies to every directional light. A light replaces it as a whole by setting `DirectionalLight::overridesDepthBias` and filling in `shadowBias`.

### Point light shadows

Set `PointLight::castsShadows` to give a light shadows. They work in deferred, forward and transparent shading, on every camera that shows shadows.

- **Six faces.** A light has one square map per direction, in the order +X, -X, +Y, -Y, +Z, -Z, stored as six consecutive layers of a second pool texture. They are aligned to the world axes and do not depend on a camera, so all cameras share them (`ShadowKey::camera` stays empty).
- **Slightly wider than 90°.** Each face has `PointShadowBorderTexels` (4) extra texels on every side that repeat what its neighbors see. The shadow filter then never reads past the edge of a face, which would leave bright seams.
- **Depth.** Reverse-Z from `getPointShadowNear` (0.05 units, less for tiny lights) to the range of the light. Objects entirely closer than that are culled. The closer parts of larger ones still cast, as the shadow pipelines clamp depth.
- **Rendering.** `ShadowManager` adds one `ShadowView` per face, after those of the cascades, and `ShadowPass` renders them like any other. Each face culls its casters separately, but only as whole meshes. A building that is a single mesh, like Sponza, is drawn completely for each face. `ShadowConfiguration::defaultPointBias` applies to all of them.
- **Sampling.** `calcPointLightShadow` in `lighting.slang` needs no matrices. The longest axis of the direction from the light picks the face, and gives the depth to compare. The texture index, resolution and normal offset come from the `ShadowRenderViewData` of the camera, and the first layer from `PointLightData::shadowIndex`. If any of them is null then the light is unshadowed. The filter is the same as for cascades.
- **Bias.** `defaultPointBias`, with the normal offset in texels of the face at that distance. Surfaces are also moved 0.1% closer to the light (`POINT_SHADOW_RECEIVER_BIAS`), because the other two are zero where light arrives head-on.
- **Which lights.** Every frame, `selectPointShadowLights` picks up to `maxShadowedPointLights` of the lights with `castsShadows` set, by brightness over the squared distance to the closest camera with shadows. A light that already has a shadow counts for 25% more (`PointShadowKeepFactor`), so similar lights do not keep swapping. The rest shine without a shadow.
- **One spare.** The pool holds one more light than can have a shadow, because layers can not be reused for `framesInFlight` frames after a light loses them. If several lights are swapped in the same frame, the extra ones go without a shadow for those frames.
- **Memory** is `pointResolution² × 4 bytes × 6 × (maxShadowedPointLights + 1)`, 30 MiB by default. The pool is created when the first light is chosen, so projects without shadowed point lights do not pay for it.

### Configuration

`EngineConfiguration::shadow` (`ShadowConfiguration`, validated by `sanitize()`):

| Field | Default | Range | Notes |
|-------|---------|-------|-------|
| `resolution` | 2048 | 32 – 4096 | per layer, shared by every directional map |
| `directionalLayers` | 8 | 1 – 1024 | pool size; 2 cameras × 4 cascades by default |
| `pointResolution` | 512 | 32 – 2048 | per face of a point light |
| `maxShadowedPointLights` | 4 | 0 – 8 | 0 turns point light shadows off |
| `directionalShadowDistance` | 100 | 1 – 131072 | how far from the camera directional shadows reach |
| `directionalCasterPullback` | 100 | 0 – 131072 | how far toward the light casters are still culled in |
| `cascadeSplitLambda` | 0.75 | 0 – 1 | 0 = uniform splits, 1 = logarithmic |
| `defaultDirectionalBias` | see above | | `defaultSpotBias` / `defaultPointBias` are reserved |

The configuration is read once at setup. The resolutions and light or layer counts size the pool textures and can't change afterwards.

---

## Conventions and invariants

### Reverse-Z everywhere

Depth is reversed (near = 1, far = 0) in every view, shadow maps included. That means:

- depth attachments clear to **0**, and the depth test is `Greater`.
- the shadow comparison is `GreaterOrEqual`, and the "lit" border value is **0** (opaque black).
- raster depth bias factors are **negative**.
- `Frustum::fromViewProjection` is called with `reverseZ = true`.

### View space is left-handed

View-space +Z points forward, so a fragment's view depth is `mul(view, positionWS).z` and is positive in front of the camera. Cascade splits are distances along that axis.

### Reconstructing a surface from the G-buffer

`RenderPerPassData` carries the inverse view, projection and view-projection matrices, plus the size of the render target in pixels and its inverse. `gbuffer.slang` builds on those:

| Function | Result |
|----------|--------|
| `pixelToUV` | Center of a compute dispatch pixel as a UV |
| `reconstructPositionWS` / `reconstructPositionVS` | World- or view-space position from UV and depth |
| `reconstructViewDepth` | Distance along the view direction, as used by the cascade splits |
| `encodeOctahedral` / `decodeOctahedral` | Unit normal to and from two values on [0, 1] |
| `calculateVelocity` | Offset in UV to where a moving surface was in the previous frame |
| `packGBuffer` / `unpackGBuffer` | `SurfaceData` to and from the targets. Emission stays separate when unpacking, because it is already exposed |

- **Size:** `viewportSize` is the whole render texture. A camera viewport is only applied by `CompositePass`, so it plays no part here. It is 0 for shadow views.
- **Background:** a depth of 0 is the background and has no surface to reconstruct. Check for it first.
- **Precision:** `GBuffer1` is `RG16_UNorm`, which keeps a decoded normal within 0.006° of the original. Read it unfiltered, since encoded normals do not interpolate across the folds of the octahedron.
- **C++ mirror:** the math is repeated in `gbufferShader_tests.cpp`, so change both together.

### Velocity

The `Velocity` target (`RG16_SFloat`) holds the movement of objects **without that of the camera**, as the offset in UV from where a surface is to where it was in the previous frame. Both ends are projected with the camera of the previous frame, so it can be added to the result of the camera reprojection.

- **Static surfaces are exactly 0**, whatever the camera does. So is the background, as that is the clear value.
- **Unlit objects** are drawn after the G-buffer and leave no velocity. They keep that of whatever is behind them.
- **A surface that was behind the camera** gets an offset that always ends up off screen, so that its history is rejected.
- **Teleports** need `SceneView::resetMotion`, see [`scene.md`](./scene.md).
- Every deferred camera writes it, with or without TAA. The `Velocity` debug view shows it: gray is no movement, more red is to the right, and more green is down.

### C++ ↔ shader structs move together

These are declared on both sides and must match exactly. Each C++ struct is padded to 16 bytes and has a `static_assert` on its size:

| C++ | Slang |
|-----|-------|
| `RenderPerFrameData`, `RenderPerPassData`, `RenderInstanceData`, `RenderPushConstants` (`renderStructs.hpp`) | `input.slang` |
| `LightData`, `DirectionalLightData` | `lighting.slang` |
| `ShadowRenderViewData` | `lighting.slang` |
| `CompositePushConstants` (`compositePass.cpp`) | `composite.slang` |
| `ToneMapper` values | `tonemapping.slang` |
| `constants::MaxShadowCascades` | `MAX_SHADOW_CASCADES` |
| `CascadeBlendFraction` (`shadowManager.cpp`) | `CASCADE_BLEND_FRACTION` |
| `PointShadowNearPlane`, `PointShadowBorderTexels` (`pointShadows.hpp`) | `POINT_SHADOW_NEAR_PLANE`, `POINT_SHADOW_BORDER_TEXELS` |

`MaxShadowCascades` is also capped at 4 because cascade splits and normal offsets travel as `vec4`s.

`gbufferShader_tests.cpp` compiles `lit.slang` and compares the reflected offset of every `PerPassData` field, and its total size, with `RenderPerPassData`. The other structs have no such test yet.

### Per-frame data is frame-buffered

Anything the CPU writes every frame lives in a `GpuBufferingStrategy::Frame` buffer and is `swapBuffers`'d to the current frame-in-flight index before it is written. Shadow layers follow the same rule through the allocator's deferred reuse.

### Decide before Render

Views, shadow allocations, cascade fits, and light lists are all fixed before the `Render` callback. Passes only read them. Adding a new kind of view means adding it in `PreRender` (for culling) and teaching `createRenderViews` how to fill its `ResolvedView`, and `writeViewData` its `RenderPerPassData`.

---

## What's not yet here

- **Spot lights.**
- **Cached point light shadows.** All six faces of every chosen light are rendered again each frame, even if nothing moved.
- **Spot light shadows.** The caster type, pool slot, and `MaxCullViews` budget exist; the pool has zero capacity and nothing allocates from it.
- **More than one shadowed directional light.** `ShadowRenderViewData` is one block per camera. Supporting more would make it one block per (camera, light).
- **Alpha-masked shadows.** The `Shadow` and `DepthOnly` variants are vertex-only, so masked materials cast (and depth-test) as if fully opaque.
- **Image-based lighting.** Ambient is a flat color, only darkened by the occlusion map of a material and SSAO.
- **More post effects.** Exposure, bloom, tone mapping and vignette are per camera, and there is a basic TAA and SSAO.
- **`DirectionalLightData::shadowIndex`** is reserved and always null; the camera → light link is `ShadowRenderViewData::lightIndex`.
- **A GPU timing overlay.** Pass timings are only logged.

---

## Useful files to read

| File | What lives here |
|------|-----------------|
| `litl/engine/src/engineCallbacks.cpp` | The `PreRender` pre-group ordering (scene → lights → shadows → materials) |
| `litl/engine/src/render/renderManager.cpp` | `onRender`, view gathering, per-view data upload, pass order |
| `litl/engine/include/litl-engine/render/renderView.hpp` | `RenderView`, `ResolvedView`, `RenderViewType` |
| `litl/engine/include/litl-engine/render/renderStructs.hpp` | Push constants and per-frame / per-pass / per-instance structs |
| `litl/engine/src/render/renderPass.cpp` | Render target resolution, render list batching, the draw loop |
| `litl/engine/src/render/passes/*.cpp` | The render passes |
| `litl/engine/src/objects/material/material.cpp` | `Color` / `DepthOnly` / `Shadow` pipeline variants |
| `litl/engine/src/ecs/systems/cullingSystem.cpp` | Camera and shadow `CullView`s, per-view visibility |
| `litl/engine/src/lights/lightManager.cpp` | Light commands, light buffers |
| `litl/engine/src/lights/directional/directionalLightSystem.cpp` | Marks the entities with a directional light as active |
| `litl/engine/src/lights/directional/directionalLight.cpp` | Where a light's direction and shadow settings come from |
| `litl/engine/src/lights/point/pointLight.cpp` | The point light counterpart |
| `litl/engine/src/render/passes/lightClusterPass.cpp` | Finds the point lights that reach each cluster |
| `litl/engine/src/lights/shadows/shadowManager.cpp` | Pool creation, cascade splits, fitting, texel snapping, upload |
| `litl/engine/src/lights/shadows/shadowAllocator.cpp` | Layer-range allocation, retirement, deferred reuse |
| `litl/engine/src/lights/shadows/pointShadows.cpp` | Point light shadow faces, and which lights get a shadow |
| `litl/engine/include/litl-engine/lights/shadows/shadowConfiguration.hpp` | Shadow settings and their ranges |
| `litl/core/src/litl-core/math/shadows.cpp` | Cascade splits and slice bounds (covered by `tests/src/litl-core/math/shadowsMath_tests.cpp`) |
| `assets/litl/shaders/lit.slang` | The lit material: surface setup, shadow inputs |
| `assets/litl/shaders/deferredLighting.slang` | The deferred counterpart: shades the G-buffer in compute |
| `assets/litl/shaders/litl/lighting.slang` | Light structs, shadow gating, cascade selection and blending |
| `assets/litl/shaders/litl/gbuffer.slang` | G-buffer packing, position reconstruction from depth, octahedral normal encoding |
| `assets/litl/shaders/litl/brdf.slang` | The BRDF |
| `assets/litl/shaders/litl/textures.slang` | Texture tables, the shadow-compare alias, 5×5 PCF |
| `assets/litl/shaders/ssao.slang` | Ambient occlusion |
| `assets/litl/shaders/taa.slang` | Temporal anti-aliasing resolve |
| `assets/litl/shaders/bloom.slang` | Bloom downsample and upsample filters |
| `assets/litl/shaders/composite.slang`, `litl/tonemapping.slang` | Bloom blend, tone mapping, vignette, sRGB encode, depth visualization |