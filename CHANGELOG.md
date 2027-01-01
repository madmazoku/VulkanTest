# Changelog

## [0.22.0] - Unreleased (AI-22)

- Check respawn clearance against actual wall faces and closed bodies, validate object footprints symmetrically, and initialise site occupancy on spawn.
- Use local lava surface heights and pit bounds for irregular pits, and sample the actual wall material for reflected light.
- Separate application modes and room generation, make shader dependencies explicit, and update the level rules and documentation.

- Replace the football with a wooden ball. **Golden core** in the menu turns it into gold: the wood chars along a branching web, gold veins come through, scales grow from it, then they melt into engraved knotwork.
- Describe pits, walls and floor coverings of a level the same way: an area with contours and a material. A pit can have any shape that is wide enough for the ball, and its walls stand at the same distance from the edge everywhere. A wall can have any shape and a material of its own.
- Let the material of an area decide what stands there: which contour it takes up on the terrain and what surface it builds inside. An ordinary pit is one such result. Hexagonal columns are another and can form a wall, a piece of the floor or stones in the lava. An upright face joins any such surface to the terrain.
- Draw the pits of generated mazes around a few points close to each other instead of circles. They keep clear of every passage, so the way to the goal stays open. The same seed now gives another maze than before.
- Put boulders and groups of round pillars on the open floor of generated mazes. The ball can roll around each of them.
- Put a few hexagonal places into generated mazes: a wall and floors of basalt columns, and pits with plates of lava whose seams glow. The top of a surface is a property of the material, so the same columns make all three. Basalt has grain, pores and a worn edge around every column.
- Cut the floor along the edge of an object of any shape, also with bays and sharp corners. The terrain itself comes up or down to that edge, so the separate ring around the altars is gone. Altars use the same code as any other shape.
- Let objects carry bodies that the ball hits: a detailed mesh to look at and a simple closed one for the contacts. A low body can be hopped over, a tall one cannot. They cast shadows but do not hide the board behind them.
- Build every object from data: its piece of the floor, bodies, carving and site. What it does in a run is code of its own that receives a few basic events: the run starts, the ball enters or leaves the site, a step has passed. The start, the goal and the checkpoints are three such sets, and the simulation knows none of them by name.
- Put three planters into every generated maze: a raised bed of flowers in the form of a leaf, with a vase and a kerb of separate stones. They stand in the middle of a room and the ball goes around them or hops on. The bed has a ground of its own, so gravel ends at the kerb. The rest of the maze stays as it was for the same seed.
- Join walls edge to edge. Overlapping walls of one material are one wall, and a wall of another material ends at the face of the later one. The granite of the outer wall is a material of its own, and the walls inside no longer melt into it.
- Round the terrain, not the walls and pits, where it ends at an upright face. A wall can stand right at the edge of a pit or over a part of it, as long as the ball still fits into the rest.
- Keep the ball rolling along a wall where the ground rises towards it. It used to stop there for a moment.
- Move the level check and the maze generator out of the level library. Whoever makes or changes a level checks it, and the game trusts the result.
- Run every configuration of a pull request in a CI job of its own, run the check programs at the same time and spread the long loops over seeds across the processor cores.

## [0.21.0] - Unreleased (AI-21)

- Show **Preparing graphics** with a progress bar while a worker thread compiles the shaders, instead of a black window. The first maze is generated at the same time.
- Log the compile time of every pipeline.
- Keep compiled shaders in a file between launches. A new driver, GPU or shader starts it anew.
- Measure the GPU time of every pass on a fixed route through the maze with `--profile-budget`.
- Compile the board shader in eight parts at the same time, one for each kind of surface.
- Shade the floor and walls out of reach of the altars without the altar code.
- Draw the ball and the walls before the floor, so that the GPU skips the floor they hide.
- Give the beacons and the glow of the lava small shaders of their own instead of two more copies of the board shader.
- Keep the bloom and output pipelines when the window changes its size or returns from the background.

## [0.20.0] - Unreleased (AI-20)

- End Vulkan render passes automatically with `boardvk::ScopedRenderPass` and use hardware `VK_ATTACHMENT_LOAD_OP_CLEAR` for `ContactMap` through `boardvk::ColorTarget`.
- Split `BoardRenderer`: `LevelBuffer` holds one level in video memory, `ShapeBuffer` the shared shapes. Render passes, barriers and format checks go through common helpers, and the renderer passes one `GraphicsDevice` instead of a pair of handles.
- Describe every scene of `--renderer-checks` in one record of `src/app/check_scenes.cpp` without changing frame numbering or captures. Error messages name the scene.
- Consolidate board descriptor bindings into `assets/shaders/board_bindings.glsl` (keeping `push_constant DrawData` out of `ball_light.frag`) and pass carving normal/view vectors explicitly into `carvingHit()`.
- Narrow `startPlace()` and `validateWalls()` to take `const LevelLayout&`.
- Compose `LevelDefinition` from `LevelLayout layout` and `PhysicsSettings physics` instead of multiple inheritance, enabling defaulted `operator==`, and narrow `makeBoardCamera()`, `makeShadowProjection()` and `boardGlassHeight()` to take `const LevelLayout&` and `const TerrainSettings&`.
- Build both `windows-debug` and `windows-release` in parallel on pull requests in CI.
- Remove **Show sight outline** and **Lava heat haze** from the menu together with `--show-visibility` and `--no-heat-haze`. The haze is always on.
- Let every board object describe the floor it covers. Placement checks and floor materials read the same parts, and altars get a stone material of their own. Rolling over them feels the same, but the stone no longer records a grass trail.
- Try the inputs of **Auto** in one order: a controller whose motion sensors fail falls back to a stick, then to the next source. Names, hints and bindings of the inputs come from one table.
- Identify simulation events by their class only.
- Play the renderer checks in a frame of their own, so neither the menu nor a controller can disturb a scene.
- Build the renderer and the interface as libraries of their own. Split the drawing data of the board into plants, lava light and vertices.
- Name the wall, object or pit in every error of a level that does not fit together.
- Print the expected and the actual value when a comparison in a check fails.
- Run CI on pull requests only. A merged branch contains the current `master`, so the second run after the merge repeated the first one.
- Keep all altar colors in `src/shared/altar_colors.h` and the differences between the three designs in one shader function.
- Remove `LevelDefinition` from `FrameScene` (reading mesh terrain, size and objects through `BoardMesh`), guard `world.objects` lookups with `objectStateIn()`, and pass beacon capture progress explicitly via `DrawData::progress`.
- Fix `gravelReliefLayer` and `gravelPlacementLayer` documentation in `src/shared/texture_layers.h`, make the bare-soil tone recovery explicit in `assets/shaders/garden.glsl`, validate `seat.radius`/`seat.rim`/`part.area` finiteness and bounds, keep `BoardObject::outerRadius()` covering all parts, use `FloorArea` in `HoldZone`, and check `BoardObject::occupies()` for grounded occupancy.
- Make `DeviceMotionInput` open/close sensors in `activate()`/`deactivate()`, present even if frame capture fails to save, reset `loadingFrames_` and retry transient swapchain rebuilds in `--renderer-checks`, add `-B` to repository Python commands, and cover `makeSceneData()` in `RenderChecks`.

- Use common floor footprints for placement and plants, and include ordinary object parts in the material map.
- Drop queued IMU data during loading and other interruptions, try all motion controllers in priority order, and clamp tilt settings.
- Validate altar dimensions and shape ranges, refresh occupancy on spawn, and fall back to the prototype after a failed first load.
- Share visual altar state between runes and beacons, type menu commands and frame outcomes, and use the same version metadata in all packagers.
- Separate general 2D geometry, texture bakers and independent test scenarios.
- Close the slits that some mazes had where four rooms almost meet in a point.
- Press the game buttons with any finger, not only the first one on the screen. **Hop** answers at once.
- Open the menu when the active gamepad is disconnected.
- Keep one copy of the game on Android when it is started again from another place.
- Scale the interface once on Wayland displays with a scale factor.
- Avoid out-of-bounds lookup in `forgetSpeeds`, validate board size/start against the frame fillet without mutating `level.layout.spawn`, reject `SeatShape` depths that reach into the lava, and replace cross-frame `string_view` HUD button IDs with `HudButtonId`.
- Filter synthetic `SDL_TOUCH_MOUSEID` down/up/motion events while the menu is closed, keep `Escape` closing the menu when a widget captures keyboard input, try all matching devices on `selectSource({kind, 0})`, track `BoardMesh::firstWallVertex()` explicitly, and print `.z`/`.w` components in `expectEqual`.
- Guard `heatBounds()`/`scissorFor()` against `NaN`/negative extents, restrict `cupMosaic` to `goalSite`, push 2D axis to `ContactMap` blur, read objects from `mesh_->objects()` in `BoardSimulation`, move `ImGui::Render()` into `InterfaceRenderer::endFrame()`, dispatch `applyBoardCommands` with `std::visit`, split `board.frag` per surface, and decompose `CrownField`.
- Reject pits and objects under the rounded foot of the frame.
- Read the board materials from a uniform buffer. The board shader now stays within the four storage buffers that Vulkan guarantees.
- Build the native Release code of Android on pull requests.
- Report launch options that exclude each other instead of ignoring some of them.
- Draw the start, the goal and the checkpoints by rules of their own instead of telling them apart by number.
- Derive the durations of captures and losses from the simulation rate.
- Check the game buttons, the open menu and the packed grass trail.
- Describe the start, the goal and the checkpoints in shader files of their own, made of common parts.
- Describe the granite of the frame and the fieldstone of the walls with one structure each.
- Validate the hold rule, the seat, the parts and the place of an object in functions of their own.
- Move the sky, the shadow projection and the zoom of the board into modules of their own.
- Keep the saved measurements of the generated boards independent of where flowers grow.
- Share the reach of the light reflected by the floor between the camera and the shaders.
- Clear both input and simulation queues whenever play is interrupted, so a queued hop cannot survive a pause.
- Read the same baked altar outline in physics and shaders. Gaps between the slab and arrows retain the ground material; the goal mosaic and its physical braking area share one radius.
- Enclose the full altar artwork in its inner floor mesh, with the apron outside every arrow. Ground material remains visible between the stones.
- Remove the universal platform lift. The object alone supplies its shape, and the apron blends the fitted ground plane with a bounded gradient.
- Reject unsafe respawn requests and insufficient wall clearance, measure the finished floor height range, and publish only valid initial runs.
- Share source selection and separate gamepad and Android haptic outputs. Back off after a rejected rumble command and reopen the Android vibrator when needed.
- Validate desktop package versions against metadata copied after a successful link.
- Reject non-manifold mesh edges and broken wall outlines, and build each board presentation and visibility cache from the same geometry before adoption.
- Separate the owner, geometric surface, material and optical profile of solid faces. Group the main draw by surface and material while retaining larger geometry-only ranges.
- Rank Vulkan devices only after negotiating the required image formats, shader limits and presentation support.

## [0.19.0] - Unreleased (AI-19)

- Keep the vertices of the board in video memory. On a desktop graphics card the shadow pass of a large board no longer reads them over the bus.
- Flash the lava only when the ball lands in a pit, not when it leaves the board over the outer frame.
- Holding the left mouse button on the field no longer levels the board for keyboard players or blocks the wheel.
- Say why a new board could not be built under the game buttons instead of inside the Physics section.
- Stop with an error on an unknown or incomplete launch option.
- Fail `--renderer-checks` when its maze cannot be built instead of drawing the previous board.
- Save the frames of `--renderer-checks` with `--capture-frames DIR` and compare two sets with `tools/compare_frames.py`.
- Rearrange the sources into modules with checked boundaries. Split the main loop, simulation step, board builder, renderer, board shader and menu into smaller parts. Levels, physics and the picture stay the same.
- Do not recreate the swapchain on every frame when a driver keeps calling it suboptimal.
- Remove the ball radius slider. The ball always has a radius of 0.40 m, the size every pit, wall and altar is built for.
- Remove the materials of the board from the Physics section. The material of the ball stays.
- Show terrain relief and feature size in metres. The available range stays the same.

## [0.18.0] - Unreleased (AI-18)

- Retry random layout generation with another seed when a floor mesh cannot be built, and log the failing seed. If every attempt fails, keep the current board instead of closing the game.
- Ignore keys, buttons, mouse and pinch gestures made while a layout is loading. A button held through loading must be pressed again.
- Poll events ten times per second while minimized or in the background, and ignore input received there. Log why a Vulkan surface cannot be created and retry it less often.
- Keep the picture upright and match tilt controls to the screen when Android rotates the game on tablets and foldables.
- When a layout fails to build, retry with a seed that cannot repeat the generator's own attempts.
- Keep the Back button opening the menu on Android 16 and newer, and survive display size changes without closing the game.
- Require a fresh press after returning to the window. A held button no longer opens the menu or resets the neutral pose.
- Keep the calibrated neutral pose when motion sensor data pauses.
- Respawn a ball that leaves the board over the outer frame.
- Give altar stone the friction of smooth ground instead of the gravel hidden under it.

## [0.15.0] - Unreleased (AI-15)

- Switch the offscreen scene buffer to linear HDR (`RGBA16F` with `sRGB8` fallback) and add a three-level bloom pass starting at quarter resolution (`B10G11R11_UFLOAT`, `RGBA16F` fallback) before highlight compression and display encoding.
- Drive rune, jewelled channel, and molten lava crack glow through true HDR emission instead of painted SDF outlines. Keep an ice-white inner spine inside a crisp sapphire halo on Start, turn Start runes off once a checkpoint is active, and breathe the completed goal's green runes and amber gem channel gently upward from steady glow.
- Warm the basalt pit walls so the lava pool genuinely illuminates the lower shaft walls as well as the ascending fissures.
- Render checkpoint and goal beacons through the additive glow pipeline with view-dependent radial and height falloff so every beacon reads as a soft volumetric pillar feeding bloom (stronger when active or complete).

## [0.14.0] - Unreleased (AI-14)

- Start checkpoint capture when the grounded ball's centre enters the thin inner ring. Hold for 0.3 seconds at a checkpoint or 0.4 seconds at the goal.
- Fill the wider outer ring with a luminous cyan or gold arc. Visited checkpoints keep a faint violet glow after the respawn point moves.
- Set the start, checkpoints and goal into distinct stone altars. Rounded stone arrows stand clear of each rim. A fine mosaic marks the braking surface in the goal bowl.
- Reserve space for altars when placing walls, pits and flowers. Pebbles near a slab stay whole or give way to soil.
- Inspect the visible triangle mesh over the textured scene with Visualization → Wireframe overlay, F3 or `--wireframe`.
- Join raised altar platforms to the terrain with a smooth, rollable apron. The physical mesh follows the same slope as the rendered surface. Local cuts preserve the terrain around pits. Rounded slab edges, recessed joints and lower arrow stones share a parallax height map.
- Carve distinct seed-based Elder Futhark rune phrases across all three altars with equal physical glyph height, bold glossy V-grooves and faceted jewelled channels (turquoise on start, amethyst at the checkpoint capture radius, amber at the goal braking boundary).
- Replace the temporary outer progress rings with a clockwise whole-rune capture wave (surge, dip, lock) and completion pulse on both stones and runes. Use distinct sapphire start and icy sky-blue active checkpoint hues, dark unvisited runes and readable violet visited runes.
- Group Forget rate, Show sight outline, Sky brightness and Lava heat haze under Visualization alongside Wireframe overlay.
- Cap Android gameplay frames at 30 FPS (two 60 Hz VSync intervals) to remove alternating 16.7 / 33.3 ms judder under FIFO present mode while performance optimisation is pending.

## [0.13.0] - Unreleased (AI-13)

- Widen the outer frame away from the play area. Round the corners and join partitions, wall shoulders and terrain-following bases in one continuous mesh.
- Carry grass and gravel up the banks at wall bases. Leave exposed soil where a pebble would run into a wall.
- Build interior walls from warm fieldstone and the outer frame from staggered granite blocks. Mortar joints follow the stone around bends, rounded ends and across the top.
- Blend grass and gravel into banks of packed earth and fine stone chips. Small patches of moss grow in the lowest mortar joints.
- Trace the camera and light through the deeper masonry relief, with rounded fieldstone faces and shallow granite chamfers.

## [0.12.0] - Unreleased (AI-12)

- Replace the checkerboard with close-cut turf. The same field covers slopes and rounded pit lips. The existing floor materials still control rolling resistance, grain and haptics.
- Add raised grass tips, clover, daisies and occasional yellow and blue flowers. Their short shadows follow the light, and tilt reveals the different heights. Plants stay in place across restarts and physics adjustments and change with the layout. The whole cluster stays clear of wall bases, pit rims and rough ground.
- Count distinct captured checkpoints in the HUD. Previously captured checkpoints retain a dim inner ring between captures.
- Cover rough ground with rounded gravel in warm soil and occasional colored glass. Stones follow the grass edge, and flowers keep clear of the transition. Rolling resistance adjusts the relief and highlights without moving the material boundary.
- Grass, clover and flowers bend under the rolling ball and spring back over three seconds. Jumps leave separate landing marks. The trail stops at gravel and breaks on respawn.

## [0.11.0] - Unreleased (AI-11)

- Hop with Space, a left click on the field, West (Square / X) on a gamepad or the touch HUD. C still levels the board. Motion flicks remain available.
- Show elapsed run time and a skull loss counter. The clock starts on leaving the start circle, includes deaths and freezes on pause or completion.

## [0.10.0] - Unreleased (AI-10)

- Add a slowly rotating spiral galaxy, drifting nebulae, two layers of twinkling stars and occasional meteors behind the maze and its fog.
- Adjust the whole sky with Sky brightness in Graphics. Lava heat haze now lives in the same section.
- Keep the ball, walls and slopes readable in shadow with soft room lighting that responds to board tilt in both camera modes.
- Add soft contact shading at wall bases and corners. Shading under the ball and on nearby walls fades with its projected area throughout a jump.
- Light materials and blend the scene in linear RGB. Ball finishes now support colored panels, roughness and metallic reflections. Preserve the sky palette and encode the result for the display after heat haze.
- Exchange diffuse light between the ball, floor and walls. Nearby surfaces pick up the colors of lit panels as the ball rolls or jumps.
- Light pit walls, nearby surfaces and the falling ball from the visible part of the lava. The glow pulses with the cracks and brightens on impact.

## [0.9.0] - Unreleased (AI-9)

- Add heat haze inside visible lava shafts and rising currents that distort the rim, nearby floor and ball as it rolls into a pit. Toggle it in the Level menu or start with `--no-heat-haze`.
- Make lava impacts visible around the falling ball with an expanding flash, a warm reflection and a short burst of stronger refraction.

## [0.8.0] - Unreleased (AI-8)

- Show current, average, minimum and maximum FPS plus P95 and worst frame intervals in live measurements.
- Focus the shadow map on visible surfaces while preserving shadows cast from beyond the viewport.

## [0.7.0] - 2026-12-16 (AI-7)

- Mark the active checkpoint in cyan and raise checkpoint and goal beacons to just below the virtual glass.
- Remember explored passages behind walls. Adjust the forgetting rate from permanent memory to instant fog. Pauses and respawns preserve exploration, and a new attempt clears it.
- Fade the maze into the night sky using the distance to the ball's visible area. One continuous fade covers floors, walls, markings, pit rims, shafts and glowing lava. Walls still occlude beacons.
- Calculate the ball's 360-degree line of sight against the rounded maze walls and perimeter. Preview its outline from the in-game menu.

## [0.6.0] - 2026-12-15 (AI-6)

- Generate a seeded 32 × 40 maze with checkpoints, open shafts and a connected rolling route.
- Paint a low-contrast star field beyond the arena with faint nebular light and twinkling reflections.
- Build constant-width inner walls with rounded ends and a terrain-following fillet in the shared collision and rendering mesh.
- Generate the maze in the background and show progress while it loads. Reduce mesh work on flat areas and straight walls.
- Keep terrain features at the same physical scale across board sizes. Round pit rims to follow the local slope and use one lava elevation across all shafts.
- Slow residual spin on contact and keep the camera steady during a hop. Respawn 0.6 seconds after touching lava.
- Use linear acceleration from the active device or gamepad for sideways movement and vertical flicks. Show the height of a hop in live measurements.

## [0.5.0] - Unreleased (AI-5)

- Add physics settings, replay with the same layout, and a live readout for tilt and ball motion.
- Add a repeatable rolling baseline for starting angle, travel time and coasting distance.
- Align the Tilt board camera with world vertical for symmetric forward and backward pitch.
- Share one indexed surface mesh between Vulkan and CPU collision queries. The floor, walls, and open
  shafts use the same geometry in the main and shadow passes.
- Support circular surface material regions that extend across triangle edges.
- Simulate the spinning sphere against the visible mesh, including slip, rebound, free flight
  and recovery on the far rim of an opening. Checkpoints and the goal require floor contact.
- Tune ball and surface materials separately in Settings. Both floor finishes retain the checkerboard.
  Their rolling resistance controls visible grain and gloss. New layouts use seeded Perlin patches,
  while the starting layout keeps a fixed patch for repeatable comparisons.
- Add rolling and collision feedback for the active gamepad, Steam Deck controls and the Android chassis.
  Rolling pulses track floor contact, surface rolling resistance and speed. A collision produces a
  pulse whose amplitude and duration (28–108 ms) scale with normal impulse. The default ball retains
  distinct impact levels up to a head-on speed of about 10 board units/s. Rolling resumes after a
  45 ms gap. The Controls menu can disable all vibration.

- Shape the start hill and finish cup in the shared collision and render mesh. The cup bottom has its
  own braking material across 80% of the cup radius. The floor uses angle-weighted shading normals
  and markings follow the slopes. Travelling pulses light the lava fissures, low translucent curtains
  and shaft walls. Lava flares where the ball touches it.
- Add independent controls for background relief (0–2 standard ball radii) and feature size
  (8–32 radii). Replay preserves the route and finish map. The perimeter shares one top elevation.

- Preserve floor contact through concave seams and reject balls that cannot clear lava shafts.
- Prefer hardware Vulkan devices, preserve shadows on painted markers, hide submerged balls and
  improve clipping at extreme zoom or during high bounces.

- Average sensor readings within a frame and support dragging the open settings menu on touchscreens.
- Report a missing formatter or CMake when Visual Studio tool discovery returns no usable path.

## [0.4.0] - 2026-12-03 (AI-4)

### Changed

- Project the board through a virtual screen above the scene in Behind glass mode. The aperture
  stays attached to the device while calibrated tilt moves the estimated viewpoint. Neutral zoom
  framing is preserved and walls and ball remain behind the screen.
- Refresh start and goal markers with clearer rings and arrows. Draw goal progress on the field
  and add light beacons for the goal and checkpoints.
- Expand the playable board to 16 × 20 and frame the view around the ball at a level-independent scale.
- Add four beveled holes. The ball rolls over the rim, falls into darkness, and respawns after 1.2 seconds.
- Add two playable checkpoints with double-headed arrows and a capture ring that stays filled
  at the current respawn point.
- Give the start marker a soft outward force after the ball begins to move.

### Tests

- Check aperture alignment, angular response, tall walls, parallax and zoom at portrait and desktop aspects.
- Verify room-locked light orientation in `BehindGlass`, hole lip roll-in, hole throat containment during fall,
  and goal/checkpoint overlap validation.

### Fixed

- Review v0.4.0: rotate room light and shadow up-vector into device space in `BehindGlass` mode, shade hole
  interiors below floor level, reduce shadow peter-panning bias, add depth read access to `shadowPass_`,
  disable back-face culling on translucent overlay beacons, and cache frame `Pose` in `prepare()`.
- Review v0.4.0: add radial hole lip slope gravity, contain falling balls inside the cylindrical hole throat,
  validate goal bounds and checkpoint overlaps, and refresh `GameMenu` input source preview on hotplug.

## [0.3.0] - 2026-11-30 (AI-3)

### Added

- Playable 3D Vulkan first board: 120 Hz no-slip rolling ball simulation (`BoardSimulation`), swept wall
  rebounds, spring-damped goal capture, random board layouts (New layout / Next layout) and interpolated pose/tilt.
- Perspective 3D board renderer (`BoardRenderer`) with world-space board tilt under fixed room lighting,
  directional shadow map pass with 3x3 PCF, procedural lit checkerboard floor, football icosahedron shader
  and separate opaque/overlay Vulkan pipelines.
- Automatic camera selection by active motion device and display, behind-glass off-axis parallax,
  manual view overrides, per-controller input selection, two-finger pinch zoom and closer portrait framing.
- Minimal in-game pause menu and HUD (`GameMenu`) with DPI-scaled progress bar, live input/sensor readout
  and build-time SPIR-V shader embedding (`tools/embed_shaders.py`).

### Fixed

- Review fixes: keep device-lifetime vertex buffer, uniform buffer and shadow map across swapchain resizes,
  complete depth subpass synchronization masks, guard zero-extent draws and validate `LevelDefinition` on reset.
- Review fixes: block mouse board tilt while the pause menu is open, keep status diagnostics non-interactive
  after input polling, keep board tilt responsive after goal completion and match keyboard reverse-braking
  speed to neutral release.
- Review fixes: align `assets/runtime` packaging between Android and desktop and use `glslang-tools` in the
  Steam Runtime 4 CI container. Windows CI verifies a checksum-pinned Khronos glslang archive before
  compiling shaders.

### Tests

- Add `BoardChecks` physics/goal/validation suite and `test_embed_shaders.py` SPIR-V header generator checks.

## [0.2.0] - 2026-11-30 (AI-2)

### Fixed

- Present acquired SUBOPTIMAL frames before rebuilding; reset semaphore indices on resize.
- Check Vulkan initialization and select a graphics/present-capable GPU/queue; roll back partial
  allocations and make shutdown repeatable, including device-loss cleanup. Use debug_utils and
  report whether optional validation is actually enabled; keep an atomic session error count.
- Route background mouse wheel/right-drag to input while widgets/popups consume mouse events.
- Disable controller IMU on motion-to-stick and reapply activation after motion-to-motion replacement;
  prohibit copying/moving SDL handle owners and reject null controller handles.
- Guard IMU sample age, nonfinite math and invalid stick deadzones; fall back on Android without IMU.
- Verify Android versionCode independently; honor Python overrides and share version validation
  with CMake without caching a stale default VERSION.
- Refresh UI scale on display changes, clamp indicator travel in tiny windows and handle Android close during focus wait.
- Re-review: defer zero-extent swapchains, recover surface loss during queries/creation, track requested
  size independently and recreate the ImGui Vulkan backend with every new RenderPass/image count.
- Re-review: show current-frame input consistently, latch right-drag ownership and pass the actual
  absolute Python interpreter to CMake, preserving virtual environments.

### Changed

- Run checksum-pinned actionlint in CI, remove unused PyYAML and require clang-format 22.1.3 locally.
- Enable compiler warnings on owned tests; align submodule names and remove stale/duplicated documentation.

### Tests

- Add headless full-screen ImGui mouse-routing regression, gyro/NaN/timestamp and IMU ownership checks,
  APK metadata packaging tests and a renderer resize/reinitialization smoke mode.

## [0.1.0] - 2026-11-29 (AI-1)

### Added

- C++20 Vulkan/SDL3/ImGui input diagnostic for Windows and Android.
- One active strategy for phone IMU, motion controller, ordinary gamepad, mouse or keyboard;
  automatic selection at startup and after device loss.
- GLM vector mathematics, relative tilt estimation, neutral calibration and virtual-controller tests.
- Windows/Linux/Android builds, tag/prerelease version handling, signed Android Release APK and desktop packaging.
- PR CI, current-master requirement, tag-triggered GitHub Releases and setup tools for branch protection.
- Documentation index, maintained module reference, development agreements and local add-to-master skill.

### Security

- Signing credentials stay in ignored signing/ and repository Actions secrets; never in source control.
- PR builds receive no release signing secrets; publication is limited to successful tag builds from master history.

### Changed

- Settings: explicit input type selection; device loss returns to Auto.
- Lowercase third_party paths; Android outputs in out/android; APKs packaged in out/releases.
- Source/output structure, test coverage and Steam Deck hardware check documented.
- CI bootstrap: explicitly install platform-tools instead of the removed legacy Android tools package.
- Pin the actual Android SDK package identifier platforms;android-37.0.
