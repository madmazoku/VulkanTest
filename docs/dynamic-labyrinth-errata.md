# Dynamic Labyrinth and Volcanic Metamorphosis — errata and delivery guide

**Design baseline** · VulkanTest `0.10.0`, master `f17b08a` after AI-10 lighting.

**Source** · *Dynamic Labyrinth & Volcanic Metamorphosis — 5-PR Summary Plan* (`dynamic_labyrinth_plan_summary.md`).

**Status** · See the [progress table](#progress) for finished work. The order of the remaining work, its scope and
the contents of each version now come from the [development plan](roadmap.md). The rules and checks below still apply
unless that plan changes them.

The player guides a football through a living garden. Meteorites open passages through stone
and cut new lava pits into the ground. Cooling leaves traversable basalt or raised rock.
An old garden can become quiet, heavily scarred ruins, then erupt again. The player should
still be able to explore, choose a route and finish by rolling.

This document supersedes conflicting parts of the five-PR summary. It includes the retained
rules so a contributor can work from the repository alone. **Decisions** record agreed
behavior. **Proposals** identify implementation choices and the suggested PR boundaries.
**Tuning** values are starting points for playtests. The labels below belong to this guide.
Assign real branch names, PR numbers and versions when each change is authorized.

## Progress

Update this table at each review. Report the current item, what passed, what still
needs manual verification and what comes next. Keep implementation, owner acceptance
and merge status distinct. A label such as 1A.2 identifies stage 1, PR A within
that stage, and its second planned commit.

**Next** · The [development plan](roadmap.md). Its stage 1 covers [2A](#pr-2a), stage 5 covers [2B](#pr-2b),
stage 7 covers [3A](#pr-3a) through [5A](#pr-5a), stage 8 covers [9A](#pr-9a). [5B](#pr-5b) and [6A](#pr-6a) follow version 1.0,
except the change to the inferno, which belongs to stage 7. The refactoring is done and the
[structure of the board](refactoring-plan.md) records its decisions.

| Stage | Item | Work | Status |
|---|---|---|---|
| 1 | [1A.1](#pr-1a) | Hop input and supported launch | Accepted, merged in #11 (`7be69a8`) |
| 1 | [1A.2](#pr-1a) | Run timer and skull loss counter | Accepted, merged in #11 (`af29c50`) |
| 1 | [1B.1](#pr-1b) | Build-time turf texture, mipmaps and rendering | Accepted, merged in #12 (`217e12c`) |
| 1 | [1B.2](#pr-1b) | Grass variation, clover and flower clusters | Accepted, merged in #12 (`64c5ac5`) |
| 1 | [1B.3](#pr-1b) | Visited checkpoint counter and rings | Accepted, merged in #12 (`76c55c2`) |
| 1 | [1B.4](#pr-1b) | Gravel, glass pebbles and material edges | Accepted, merged in #12 (`696384e`) |
| 1 | [1B.5](#pr-1b) | Recovering grass trail and landing marks | Accepted, merged in #12 (`0c5a5b0`) |
| 1 | [1C.1](#pr-1c) | Thicker perimeter, floor fillets and wall junctions | Accepted, merged in #13 (`6c0a583`) |
| 1 | [1C.2](#pr-1c) | Fieldstone, granite and relief comparison | Accepted, merged in #13 (`76537bd`) |
| 1 | [1C.3](#pr-1c) | Shared earth and crushed stone finish at wall bases, deeper masonry relief | Accepted, merged in #13 (`6a462a5`) |
| 1 | [1D.0](#pr-1d) | Capture timing, inner trigger and luminous outer ring | Accepted, merged in #14 (`e880e9f`) |
| 1 | [1D.1](#pr-1d) | Three altar designs, protected ground, textured goal bowl and wireframe overlay | Accepted, merged in #14 (`a2b5f0d`) |
| 1 | [1D.2](#pr-1d) | Distinct carved rune phrases, jewelled joints and resting states | Accepted, merged in #14 (`ff83839`) |
| 1 | [1D.3](#pr-1d) | Capture wave, beacon states, completion pulse and Android 30 FPS cap | Accepted, merged in #14 (`ff83839`) |
| 1 | [1E.1](#pr-1e) | Post-process glow / bloom in `ScenePass`, altar cusp pulse and warm lava walls | Accepted, merged in #15 (`4d8af13`) |
| 1 | [1E.2](#pr-1e) | Quarter-res bloom optimization and soft-edged beacon cores | Accepted, merged in #15 (`8f2dab0`) |
| 1 | [1F.1](#pr-1f) | Draw opaque occluders before the floor | Merged in #21 (`025d5cc`) |
| 1 | [1F.2](#pr-1f) | Skip masonry self-shadow tracing in full shadow | Planned |
| 1 | [1F.3](#pr-1f) | Reject distant grass trail queries with one bounds test | Conditional on a live-trail comparison |
| 2 | [2A](#pr-2a) | Pits of any outline | Planned |
| 2 | [2B](#pr-2b) | Live geometry changes and fog preservation | Planned |
| 3 | [3A](#pr-3a) | Event scheduling and route safety | Planned |
| 3 | [3B](#pr-3b) | Meteor waves, warnings and impacts | Planned |
| 4 | [4A](#pr-4a) | Destructible walls | Planned |
| 5 | [5A](#pr-5a) | Cooling and traversable basalt | Planned |
| 5 | [5B](#pr-5b) | Basalt masses and difficulty settings | Planned |
| 6 | [6A](#pr-6a) | Atmosphere and local effects | Planned |
| 7 | [7A.1](#pr-7a) | Football panels and seams | Cancelled, a wooden ball replaces the football |
| 8 | [8A](#pr-8a) | Performance and graphics profiles | On hold |
| 9 | [9A](#pr-9a) | Gameplay audio | Unscheduled |

**Accepted · 1B.2** · `AI-12-living-garden`, version `0.12.0`.
Base [PR #11](https://github.com/madmazoku/VulkanTest/pull/11) (`769473e`).
Windows Debug and Release and Linux Release (WSL) each passed 8/8 CTest cases.
All 21 Python tests passed. Windows Debug smoke and renderer checks reported zero
validation errors. The Android Debug APK built. All four builds produced identical
turf and plant data. Phone and Steam Deck hardware checks remain open.
The owner accepted the refined turf, sharper flowers and clearance at walls, pits and rough floor.

**Accepted · 1B.3.** Windows and Linux Release each passed 8/8 CTest cases,
including checkpoint capture, revisits, death and restart. Windows Debug renderer
checks completed with zero validation errors, and Android Debug built successfully.
First captures and recaptures match the original animation frame by frame.
Previously captured checkpoints keep the dim inner ring while inactive. Phone
and Steam Deck hardware checks remain open.

**Accepted · 1B.4.** Rounded stones sit in warm soil. The baked tile has
28 glass pebbles among 924 stones. Soil blends with grass along the physical contour.
Keep or omit each pebble using its fixed centre. The silhouette masks both grass
layers. Omitted stones leave the underlying soil intact. The planting margin beyond the
projected flower footprint is 0.28 board units at gravel. Rolling resistance still
affects grain, gloss and rolling feedback.

Windows Debug, Windows Release and Linux Release (WSL) each passed 8/8 CTest cases.
All 23 Python tests passed. Windows Debug renderer checks reported zero Vulkan
validation errors. Android Debug built successfully. All four builds produced
identical garden data. Windows captures covered the prototype disk and seed 913
in both cameras at zoom 0.8 and 1.9, including low and high resistance on seed 913.
Phone and Steam Deck hardware checks remain open. Check the finished masonry
against the ground banks in 1C.3.
The owner spotted gravel under the goal markings and pebbles cut by the cup rim.
See the protected altar footprints in 1D.1.

**Accepted · 1B.5.** The ball presses grass, clover and flowers
at the contact point, including impacts that rebound in the same step. Plants
recover over 360 simulation ticks. The trail retains at most 32 samples and
uses 592 bytes in the scene uniform buffer. Four blocks of eight segments
allow the shader to skip distant parts. Only live turf receives the effect.
When local damage arrives, keep this mask in sync with surviving turf.

Windows Release and Debug and Linux Release (WSL) each passed 8/8 CTest cases.
All 23 Python tests passed. Windows Debug renderer checks reported zero Vulkan
validation errors. Windows Release smoke passed and the Android Debug APK built.
Windows captures covered rolling over flowers, jumping, gravel, different
resistance settings and fog on seed 913. After recovery, a sample of the lawn
behind the ball matched the unpressed reference pixel for pixel in both camera
modes at zoom 0.8 and 1.9. Phone and Steam Deck hardware checks remain open.
The complete PR 1B merged in [PR #12](https://github.com/madmazoku/VulkanTest/pull/12)
(`5f42f41`).

**Accepted · 1C.1.** Branch `AI-13-ancient-walls`, version `0.13.0`.
The perimeter extends 0.48 units outwards. One contour joins its crown, corners
and floor fillets to the partitions. A 0.15-wide, 0.10-high fillet lets the
smallest ball reach the upright face without riding up a quarter-circle ramp.
The visibility mask extends its edge texels over the frame.

The owner spotted pebbles sliced at the foot of the wall. The ground bank
moved forward from 1C.3. Grass and gravel continue onto each fillet in board XY.
Grass thins to soil as the bank rises. Sampling the blurred wall footprint at
each pebble centre removes the whole stone if it lies too close to masonry.
Keep these transitions when introducing granite and fieldstone in 1C.2.

Windows Release and Debug and Linux Release (WSL) each passed 8/8 CTest cases.
All 23 Python tests passed. Windows Release smoke passed. Windows Debug
renderer checks reported zero Vulkan validation errors. Contact tests cover
both menu radius limits at a T junction. Windows captures covered an oblique
join, a corner, a straight frame and a free end surrounded by gravel in both
camera modes on flat and maximum relief terrain. The Android Debug APK built.
Phone and Steam Deck hardware checks remain open.

**Accepted · 1C.2.** Warm fieldstone courses and staggered
granite blocks share board coordinates across sides, crowns and rounded ends.
The frame follows its rounded inner boundary. Explicit surface regions take
priority. The two new build-time layers add 2.67 MiB including mipmaps.
Geometry, contact materials and the grass and gravel banks stay as in 1C.1.

Of 64 fieldstone layouts, seed 73115 gave the smallest directional variation.
Projecting the periodic Voronoi edges across 180 headings gave 2.030 to
2.068 joints per board unit before the small surface warp. A regression test
compares the rasterized spacing in six directions with a 5% tolerance.

Keep normal mapping. Eight-step parallax occlusion added a little depth close
up but hid thin mortar lines at grazing angles. Windows comparisons covered
both cameras, a straight and an oblique junction, a bend, a rounded end and a
frame corner at zero and maximum relief, plus layout 913. On an RTX 5090 at
1100 × 820 the flat test scene took 0.361 ms with normals and 0.387 ms with
parallax (median GPU time for the scene pass, 480 timed frames per variant
across four matching views and three runs). Timings on layout 913 varied
considerably with GPU load. These figures do not predict phone performance.

Windows Release and Debug and Linux Release (WSL) each passed 8/8 CTest
cases. Windows smoke and Vulkan validation passed. The Android Debug APK
built. All three platforms baked identical texture data. Phone and Steam
Deck hardware checks remain open. The owner asked for stronger relief during the 1C.3 review.

**Accepted · 1C.3.** All four floor and wall combinations share
one bank finish. The same packing as the gravel tile produces angular chips
at a smaller scale. One tile spans 1 board unit compared with 4.48 for
gravel. The additional mipmapped RGBA8 layer costs 1.33 MiB. The bank follows
the existing fillet, leaves whole pebbles exposed and varies in width. Earth
settles higher in recessed joints with occasional moss. Contact materials,
physics and wall geometry are unchanged.

The owner accepted the bank appearance and requested deeper masonry. The final
shader uses parallax occlusion mapping with a 16-step ray and interpolation
in its last interval. A rounded relief profile of 0.07 units for fieldstone
and 0.035 for granite drives the surface normal. Up to five additional light
samples shade the mortar and ambient light is reduced in recesses. The offset
fades as the view approaches a silhouette, on the bank and when a joint becomes
subpixel. The masonry still shares its board XYZ layout across surfaces.

Windows captures cover both cameras, grass and gravel against both kinds of
stone, a curved partition, rounded ends and frame junctions on flat ground
and at maximum relief. Windows Debug, Windows Release and Linux Release each
passed 8/8 CTest cases.
All 28 Python tests passed. After the visual comparison, the owner preferred
the deeper relief. The subsequent hardware comparison used the same scene,
five fixed camera poses and the order normal/POM/POM/normal on each device.
Each pose supplies 352 measured frames per variant after warmup. GPU timestamp
queries measure preparation, scene rendering and compositing separately from
present intervals.

On the RTX 5090 at 1600 × 1000, the median full GPU time rose by
0.078–0.137 ms (0.63–0.69 ms to 0.70–0.83 ms). Both variants reached
165 FPS. On the Samsung SM-S908B with Xclipse 920 at 1080 × 2316, the
optimized native Android benchmark sustained 60 FPS in all five poses with
both variants. Across the three close views the median full GPU time was
14.10–14.49 ms before and 14.17–14.83 ms after, an increase of 0.06–0.34 ms.
The default-zoom views returned slightly lower GPU times with POM; automatic
GPU clock scaling limits conclusions about the intrinsic shader cost.
The worst new per-pose GPU P95 was 14.98 ms and present-interval P95 stayed
at or below 17.70 ms. Android reported thermal status 0 throughout the short
test. The benchmark covers scripted garden views. Extended sessions and future
scenes with many meteorites remain unmeasured. Retain POM for this PR.
Windows smoke and Vulkan validation passed. The Android Debug APK built.
Windows, Linux and Android produced identical texture data. Phone performance
was checked as above. Steam Deck hardware and extended gameplay checks remain
open.

**Accepted · 1D.0.** The thin checkpoint ring marks the capture radius.
The outer ring fills clockwise in cyan over 0.3 s. Visited sites retain a faint
violet track. The goal fills in gold over 0.4 s. These timings carry over to runes.

**Accepted · 1D.1.** The start hill, both checkpoints and the goal bowl use three
stone designs. Each has a circular mesh with its base at the mean elevation
of the original cut circumference. A separate triangulated apron joins the level rim to the graded,
slightly sloping cut. The height profile matches value, slope and curvature
at both ends before tessellation. Stones, joints and shallow arrows use
parallax and self-shadowing. The braking mosaic follows
the physical braking material. Placement reserves the full reach of the arrows.
On the ground a tighter outline excludes overlapping pebbles and keeps the gaps
between stones open. A seed may yield a different layout if the previous one
left too little space for an altar. The optional wireframe under Visualization
shows the visible mesh over its textures. The rune wave replaced the
temporary rings in 1D.2–3. Check wall fillet and cap density when profiling geometry.

**Accepted · 1D.2–3 and 1E.** [PR #14](https://github.com/madmazoku/VulkanTest/pull/14)
added the twelve-glyph phrases, jewelled channels, capture wave and completion
pulse. [PR #15](https://github.com/madmazoku/VulkanTest/pull/15) added HDR bloom,
soft beacons and warm shaft walls. The [frame budget](frame-budget.md) records
the `v0.15.0` reference measurements from PRs #16–17.

## Nine stages and seventeen PRs

Read the [shared rules](#shared-rules) before starting a PR. The table lists
delivery order. Dependencies describe the minimum feature prerequisites.
Stages 1–6 cover the garden and dynamic labyrinth. The last three stages
separate football detail, graphics profiles and sound.

| Stage | PR | Depends on | Playable or inspectable result | Original scope |
|---|---|---|---|---|
| 1 · Living garden | [1A](#pr-1a) | AI-10 | Hop on every input type, run clock and loss counter | 1 |
| 1 · Living garden | [1B](#pr-1b) | 1A | Turf, gravel, legible surfaces and a recovering grass trail | 1 |
| 1 · Ancient walls | [1C](#pr-1c) | 1B | Continuous stone walls and natural transitions to the garden | 1 |
| 1 · Ritual altars | [1D](#pr-1d) | 1C | Read purpose, checkpoint history and capture progress from carved stone and light | 1 |
| 1 · Post-process glow | [1E](#pr-1e) | 1D | Soft bloom in `ScenePass` for runes, gems, lava and future meteors | New |
| 1 · Rendering | [1F](#pr-1f) | 1E and device measurements | Reduce redundant floor and wall shading at native resolution | Early work from former 7A |
| 2 · Mutable surfaces | [2A](#pr-2a) | 1D | Play a fixed board with pits of any outline that respect altar footprints | 2 |
| 2 · Mutable surfaces | [2B](#pr-2b) | 2A | Change a board during a run using scripted events, preserving fog and play state | 2 |
| 3 · Meteorites | [3A](#pr-3a) | 2B | Inspect repeatable candidate events and route decisions in test scenarios | 2 |
| 3 · Meteorites | [3B](#pr-3b) | 3A | Play the opening wave and later floor strikes, including death and shock | 2 |
| 4 · Destructible maze | [4A](#pr-4a) | 3B | Breach interior walls and see through the gap immediately | 3 |
| 5 · Volcanic terrain | [5A](#pr-5a) | 4A | Watch pools cool, cross rough basalt and reopen it with a new strike | 4 |
| 5 · Volcanic terrain | [5B](#pr-5b) | 5A | Raise, split and erode basalt masses using the wall rules | 4 |
| 6 · Atmosphere | [6A](#pr-6a) | 5B | Garden life, ash, sparks and lighting respond to damage and current activity | 5 |
| 7 · Football | [7A](#pr-7a) | 1A | Detailed football with recessed seams after the dynamic labyrinth | Former 1F |
| 8 · Performance and graphics profiles | [8A](#pr-8a) | 1F findings and device measurements | Switch graphics profiles during a run | Former PR11, on hold |
| 9 · Sound | [9A](#pr-9a) | Ball contacts and 3B meteor events | Hear surface changes, collisions, nearby warnings and distant impacts | New |

A campaign is now part of the [development plan](roadmap.md). A minimap and a GPU physics rewrite
remain outside the roadmap.

## Changes to the five-PR summary

| Original assumption | Current decision or correction |
|---|---|
| One PR per feature group | Stages 1–6 cover the dynamic labyrinth. Football detail, graphics profiles and sound follow separately. Each stage can span several PRs. |
| A timer and a stone goal cup | Count lost balls with a skull. Give the start, checkpoints and goal distinct protected altars with stone arrows and carved rune phrases. |
| Fixed trail sampling | Adapt samples to path curvature, speed and age. Flowers and uneven grass provide motion cues without a grid. |
| Generated games always start empty | Dynamic starts empty. Classic keeps static hazards. Respawning preserves the current board. |
| A single latest impact can represent the storm | Every simultaneous warning and impact needs its own timing, footprint and target kind. |
| One reachability check per candidate | Check scheduled changes in order. Protect the current save and surviving player while allowing remote branches to close. |
| Every breach opens a passage of fixed width | Subtract the same shape from stone and raised basalt. Remove fragile remnants. Partial cuts are valid. |
| Preserving fog during a mesh swap | Refresh affected geometry and sight within the same attempt. Retain explored ages even for a stationary player. |
| Cooling lifetime automatically follows strike interval | Tune cooling independently. Rising basalt can be struck and split again. |
| One devastation value drives all effects | Separate lasting damage, current heat and local conditions. Quiet black ruins can become active again. |

For unresolved choices see [tuning](#tuning-and-open-choices). For the manual approval
cycle and test commands see [review and verification](#review-and-verification).

## Shared rules

### One impact, one outcome

**Decision.** Commit to one target kind and one irregular XY danger footprint before
displaying a warning. Use the same footprint for the warning, direct-hit test and the
initial terrain operation. The ball can die in either kind of strike. The material at the
target determines what happens to the board.

| Target at the scheduled impact | Terrain operation | What remains |
|---|---|---|
| Turf, gravel, cooled basalt, old rubble | Floor strike | Open a molten pit |
| Existing molten pool | Floor strike | Extend or reheat the pool, counting overlap once |
| Interior stone wall or junction | Obstacle strike | Subtract the footprint, leave traversable scorched rubble |
| Raised basalt mass | Obstacle strike | Apply the same subtraction, leave solid basalt crust or debris |
| Outer frame, start, goal, any checkpoint, any other object embedded in the floor | Protected | Reject damaging candidates, including their edge effects. A scripted command may still raise or lower a whole embedded button |

A strike never both breaches an obstacle and opens a pit. A later floor strike may hit
the exposed rubble. A wide obstacle can retain part of its thickness. Avoid enlarging
the danger area to force a through passage. Extra fragments removed for structural
cleanup leave solid ground and cause no extra lethal area.

**Proposal for boundaries.** Test the projected ball center against the displayed area
at the impact tick, including its boundary and airborne balls. Show the final footprint
after clipping and smoothing. For a floor strike, include any newly lethal bridge to an
older pool. Preserve the old pool's existing hazard. Keep neighboring walls intact.
For a wall strike, show the entire danger area, including adjacent walkable ground.
The destructive subtraction applies only to the obstacle. Test the boundary explicitly.

### A route through a changing board

**Decision.** Initially the start, goal and both checkpoints must be connected. After
each change, preserve a rolling route to the goal from the active checkpoint, or the
start until a checkpoint is active. Also preserve a route for the surviving ball.
A direct hit removes the live-ball requirement for that death. The spawn route still
has to work. Protect the complete altar footprints defined in [1D](#pr-1d),
including projecting arrows, even when a site becomes unreachable.

Old corridors, unused checkpoints, previously active checkpoints and side branches
may be cut off. A new shortcut may replace an old route. No jump is required on the
guaranteed paths. A route may begin by taking the ball away from the goal.

**Proposed validation procedure**

1. Maintain the current board and the scheduled changes. Evaluate a candidate in
   impact-time order with a deterministic tie-break. Validate every affected intermediate
   state, including later events whose assumptions change. A future breach cannot rescue
   a route lost earlier. Recheck candidates when cooling or checkpoint activation changes
   the relevant state.
2. Derive usable floor from the same geometry as collision. Include ball radius, a safety
   margin, wall feet, pit lips, rubble and terrain. Flood from the goal to test both
   required origins on an undirected clearance map. Reject diagonal corner cutting.
   Validate tight slopes and exits with actual rolling physics. A 2D flood alone cannot
   certify that a ball can climb out.
3. Check the local area the player can plausibly reach before impact. Use speed, time
   remaining, possible acceleration and nearby connected passages to identify pockets
   that could be cut off. Avoid requiring full-board connectivity. Use direction of travel
   for prioritization only. Account for a jump, wall contact and a supported landing.
4. Prefer rejecting unsafe candidates **before** warning. Once warned, keep the promised
   type, place and deadline stable. Revalidate the actual surviving position and current
   spawn before applying the change. If an exceptional conflict remains, keep the last
   valid board and visibly cancel the strike. Never silently move it, swap its type or
   count a death for the cancellation. Confirm this fallback in 3A.
5. Skip a strike if a bounded search finds no safe candidate. Preserve a valid run even
   at extreme rates. Test long sessions with repeated impacts at the same location.

A voluntary **Return to checkpoint** action charging one loss was discussed as a possible
recovery aid. It remains optional and cannot replace route validation.

### Run state and ownership

| Event | Clock and losses | Board, events and exploration |
|---|---|---|
| Spawn before first departure | Show zero | Wait for exit from the start circle |
| First exit | Start once | Arm the opening wave in Dynamic mode |
| Death and respawn | Clock continues, one loss at death | Keep damage, checkpoint and fog memory. Pause incoming threats through respawn grace |
| Menu or background | Freeze gameplay time | Freeze gameplay deadlines, thermal time and fog aging |
| Goal complete | Freeze the result | Stop gameplay mutations |
| Restart or successful physics replay | Reset | Restore the original layout and seed, clear damage, pending events, trail and fog |
| New layout | Reset | Generate a fresh seed and world |

**Proposal.** Advance decisions on the existing 120 Hz simulation clock. Keep separate
deadlines for the run timer, hazards and presentation. Pause countdowns consistently
during death and grace, including already visible warnings. Restart replays the candidate
stream. Decisions can differ when player motion changes. Record seed, tick, event order,
footprint and rejection reason for reproducible failures.

Keep one active input strategy. Input supplies intent and measured motion. Simulation owns
gameplay, geometry revisions and event outcomes. The renderer consumes a consistent world
snapshot. Haptics consume the same contact and impact events. Background work may prepare
a change, but worker completion order must never decide a hit. Use GLM and the existing
subsystems. Keep platform input names out of physics and Vulkan objects out of gameplay.

## Stage 1 · Living garden

### PR 1A

**Hop, run clock and loss HUD.** Keep existing static levels and the physics of IMU flicks.

1. **Input and launch.** Route a one-shot `Action::Hop` through the existing supported
   release in [BoardSimulation](../src/play/simulation.cpp). Space hops, C remains
   Neutral. Use left click on the field and West on both gamepad strategies (Square
   or X). Keep right drag, zoom, neutral, menu navigation and motion flicks. The touch
   HUD includes a Hop button. Handle UI capture, held buttons,
   pinch, focus loss and device changes. Consume one request once even when a render
   frame spans several physics ticks. Avoid stacking a simultaneous flick and button.
2. **Run HUD.** Apply the [run rules](#run-state-and-ownership). Show `MM:SS.d` and a
   simple skull with a cumulative loss count. Attempts are unlimited. The existing
   `respawns` increases at respawn, so count the death when it occurs. Make the
   distinction observable during the death animation.

**Check.** Extend `InputChecks`, `UiChecks` and `PlayChecks`. Verify one
launch per press, no midair relaunch, no accidental launch over Menu or Neutral, and
equal timing at different frame rates. Leave and re-enter the start, die before and
after a checkpoint, pause, finish and restart. Review the HUD at phone size.

### PR 1B

**Living garden.** Keep the existing gameplay and marker shapes. Use a painterly
miniature world with rounded forms, clear color groups, restrained fine detail
and soft, physically responsive light. Avoid ink outlines. Keep this style through
stage 6 as living greens give way to ash and glowing rock.

1. **Turf.** Bake a small repeatable material with mipmaps at build time, upload
   once per device and keep details fixed in board space. Use periodic smooth
   fields with matching slopes and curvature where appropriate. Filter the fine
   grain at distance and match the average color in indirect light. Preserve the
   continuous coating around pit rims. Keep rough patches readable during this step.
2. **Plant variation.** Combine irregular broad tones, small groups of blades,
   clover and clusters of daisies into motion cues. Avoid a visible grid or mowing
   stripes. Use the layout seed and board coordinates so changes to physics or a
   local rebuild keep distant flowers in place. Use a layered surface material.
   Model tips, clover leaves and flower heads at separate apparent heights. Give
   each its own bends and cast short shadows along the room light. Sample external
   shadows at each visible layer's height. In full shade retain diffuse shading
   on curled petals and soft occlusion under leaves and blooms. Camera and
   light projections must agree in both views. Keep groups clear of rounded wall
   ends, fillets, the perimeter, pit lips and rough floor. Reserve enough space for
   the entire group at maximum projection. Do not displace the collision mesh.
3. **Visited checkpoints.** Count distinct captured checkpoints in the run HUD as
   visited/total. The original ring display was replaced in [1D](#pr-1d).
   Hold the grounded ball inside the amethyst channel for 0.3 seconds to capture.
   The history survives deaths and resets on a new run. Capturing a point again can move the
   respawn location without increasing the count. Checkpoints remain optional for victory.
4. **Gravel.** Replace the temporary rough finish with rounded pebbles in warm
   soil. Try 2–4% colored glass pebbles with subtle highlights and no emission.
   Use the [material map](../src/board/material_map.h) for the
   physical boundary, with a narrow visual transition. Keep the whole-group clearance
   check from 1B.2. Allow for the width of the transition when placing flowers.
   Keep placement independent of camera tilt and the blended colour of an edge pixel.
   Keep editable resistance (defaults 0.020 and 0.075) linked to grain, gloss
   and rolling feedback.
5. **Trail.** Flatten **grass blades, clover and flower heads** under the ball
   at each supported contact. Let height, bend, sheen and the short plant shadows
   respond together to local pressure. Keep the underlying layout fixed. Leave a
   recovering strip after the ball rolls away, returning to the original plants
   over about three seconds. Compress samples by curvature, speed and age within a
   bounded budget. Preserve turns, bounces, takeoff and landing. Break the trail
   over non-turf, in flight, at death and on respawn. Stamp a landing on grass.
   Erase destroyed turf locally. Treat the original 24 points, 400-byte estimate
   and 98% early-out rate as hypotheses.

**Check.** Compare both cameras at near and far zoom over the same trajectory.
Check rolling speed perception, distant shimmer, resistance edits and fog.
Look for a trail across a jump, a shortcut across a bounce or a line joining
death to spawn. All three are defects.

### PR 1C

**Ancient walls.** The frame should look massive and permanent. Interior
partitions should read as smaller stones that a later meteorite could break.
Review the playable shape before adding surface detail.

1. **Wall geometry.** Thicken the frame outwards, keeping its inner face,
   passage clearances and uniform crown height. Round its base into the floor.
   Blend the geometry and normals wherever a partition meets the frame. Inspect
   the outside corners, exposed ends and crown junctions. Keep collision, shadows,
   visibility and camera bounds consistent with the new profiles.
2. **Masonry.** Use warm rounded fieldstone for interior walls and large dark
   granite blocks for the frame. Anchor each stone in board XYZ so the same
   block continues across a bend, a rounded end, the crown and a future cut.
   Compare normal mapping and parallax occlusion mapping on the same joints
   at matched seed, tilt and zoom. Choose by visible depth, stability at grazing
   angles and measured GPU cost. Fresh chips and scorched cuts belong to 4A.
3. **Wall bases.** Give the banks from 1C.1 one shared visual material for
   all four combinations of grass or gravel with fieldstone or granite. Use
   matte, compacted earth with fine angular chips of crushed stone. Keep the
   chips visibly smaller than the rounded gravel pebbles. Preserve the existing
   contact materials and collision profile.

   Let grass thin out and whole pebbles become sparser towards the wall.
   Follow the local terrain and vary the height of the soil line slightly
   where earth settles into the lowest masonry joints. Try sparse moss in
   sheltered seams. Check all four combinations on slopes and around rounded
   ends for clipped pebbles, cut flowers and a conspicuous straight stripe.

**Check.** Compare a straight wall, a bend, a rounded tip and an oblique
junction with the frame in both cameras on flat ground and at maximum relief.
Look for cracks, hard lighting seams, texture jumps, floating bases and fog leaks.
Roll along the frame and into junctions with small and large balls. Check for
snags, unintended hops and narrowed passages.

### PR 1D

**Ritual altars.** A player should recognize the type from its silhouette and
the four stone arrows, read its state from light, and identify the individual
site by its carved phrase. Use broad, gently bevelled shapes, restrained colour
and a few large details. Reuse the stone finish established in 1C.

   > Superseded in `0.22.0`: the cut follows the rim of the platform, which may have any shape. There is no
   > separate apron. The terrain itself stays level beside the rim and returns to its own height within 1.2 m.

1. **Structure and ground.** Cut a circular opening and insert the entire
   altar platform, including all four arrows. Before grading any site, sample
   the original terrain at equal intervals along each cut circumference.
   Set the base to the mean of these samples and keep the platform rim level.
   Fit the slope of the outer edge to the same samples and bound the gradient
   of the apron so the ball can climb it under ordinary tilt. Ease back into
   the original terrain beyond the cut with a quintic blend. Nearby sites
   whose grading zones reach each other's cuts share a common reference
   plane.

   The common platform has no artificial vertical offset. The object supplies
   its own height profile, including any rise or depression. The apron spans
   another 42% of the base pad radius beyond the complete artwork. Match the
   height, slope and curvature at both joins using quintic Hermite profiles.
   Match the circumference and middle of the apron to the terrain sampling
   pitch. Keep a narrow strip at either end to meet the rim and the cut at a
   shallow angle. Use a fan for the flat checkpoint and add profile rings only
   for the hill and the cup. Split only the triangles crossed by the cut.
   Pits retain the original terrain planes up to the lip without grading.
   Check the actual triangle angles and roll onto the platform from rest
   at 25°. The starting hill and goal bowl retain their heights relative to
   the platform. The gaps between the stone parts inherit the terrain material
   at their world positions. The ball rides the same surface that casts
   shadows.

   Leave a gap between the rim and each arrow. Use separate low stones with
   coloured inlays, rounded tips and a square or radially elongated shaft.
   Mirror the two checkpoint heads. Vary grain and seams slightly. Trace
   parallax for the carving and half-depth arrow stones. Keep the capture
   channel anchored to the trigger radius across the joints.

   | Site | Construction | Direction and permanent inlay |
   |---|---|---|
   | Start | A raised central cap and four radial stones following the existing hill | Outward, turquoise |
   | Checkpoint | A level central slab framed by four paired arrowheads. All checkpoints share this design | Both ways, violet |
   | Goal | A heavier rim and broad descending bands following the existing bowl | Inward, gold |

   Give the braking surface a fine, matte mosaic of closely set stones. Try
   shallow concentric bands to show the descent. Follow the actual `Cup`
   material boundary, normally the inner 80% of the goal radius. Tie grain and
   sheen to its rolling resistance. Keep the contact slope continuous across
   the bands. Loose garden gravel would suggest the ordinary rough floor.

   Define one footprint per site covering the centre, carved slabs, rim and
   all arrow tips. Give it visual priority over generated and authored gravel.
   Exclude whole pebbles by radius, flower clusters, turf and trail marks from
   this footprint. Blend into the surrounding garden outside the stones.
   Keep the nearby protected vegetation alive through later burning. Use the
   footprint for future damage checks and retain the existing gameplay radii.

2. **Carving and identity (1D.2, accepted).** Use the accepted 1D.1 build
   (`a2b5f0d`) as the visual baseline. Preserve the four glazed stone arrows,
   including their shape, colour response, gloss and separation from the rim.
   Keep the existing stone finishes, parallax, terrain joins and collision
   profiles. The channel and the checkpoint trigger use the same radius.

   **Rune slots.** Lay out 12 separate Elder Futhark glyphs at a constant
   30° pitch. Start 15° clockwise from the top arrow, placing three signs
   between each pair of adjacent arrows. Centre every sign in its own radial
   slot, with consistent height, baseline and stroke weight per altar. Allow
   for the widest glyph, its bevel, weathering and irregular joints. Keep the
   complete carving on the face of one stone. No painted slot borders, shared
   underline or cursive joins. Align the grooves, letters and stone relief
   under parallax so the inscription stays attached at oblique angles.

   - **Start and checkpoints.** Retain eight rim stones. Alternate four 60°
     stones centred on the arrow axes with four 30° stones on the diagonals.
     Each wide stone carries two glyphs and each narrow stone carries one.
   - **Goal.** Keep twelve 30° stones, one sign per stone. Put the joints
     between slots, including a joint on each arrow axis.

   Choose a distinct phrase for each site from the full set of 24 glyphs
   using the layout seed and stable site identity. These are identifying
   sequences, with no translation required. Both checkpoints share one
   construction but have different phrases. Preserve them across respawns,
   restarts, physics changes and local rebuilds. The drawings illustrate
   spacing only. Keep glyph selection independent of mesh generation.

   **Jewelled joint.** Recess a narrow channel between the rune stones and
   the inner construction. Set small polished, faceted stones into it. Vary
   their length, width, facet angle, spacing and tint subtly and repeatably.
   Keep the channel centred and the stones inside it, including at the wrap
   around the circle. Leave a little dark grout between pieces. Catch moving
   highlights as the board tilts. Keep the gems quieter than the lit runes.
   The rune spacing stays regular even where the individual gems vary.
   These details do not introduce bumps, steps or changes to ball physics.

   All percentages below are distances from the centre in units of the
   individual site's gameplay radius, before adding the rim and apron.

   | Site | Inner construction | Channel and gameplay meaning |
   |---|---|---|
   | Start | Round summit cap with a joint at 36% and four sloping shoulder stones | Turquoise stones at 55.5%. Decorative only. |
   | Checkpoint | One flat centre slab | Amethyst at 56%, matching the site of `checkpointAltar()`. Capture requires floor contact inside this channel. |
   | Goal | Descending courses at 59% and 37% with a darker centre | Amber at the 80% braking boundary (`cupMaterialRadiusFactor`). Settle within 28% at speed ≤ 0.16 board units/s. |

   **Implementation.** [Baked stonework](../tools/bake_turf.py) and
   [altar shading](../assets/shaders/altar.glsl) share the channel dimensions.
   Every site uses 0.164 board units of glyph height with glossy V-grooves.
   Preserve the glazed arrows, readable spacing and the different start and
   active checkpoint colours at both zoom limits.

   | Checkpoint state | Carved glyphs | Beacon |
   |---|---|---|
   | Unvisited, inactive | Dark recessed stone | Violet |
   | Visited, inactive | Soft violet glow | Violet |
   | Active respawn | Bright blue glow | Blue |

   The permanent inlay identifies the altar even while its glyphs are dark.
   The sapphire start inscription goes dark after the first checkpoint capture.
   The waiting goal has an amber channel and dim carvings.

3. **Capture and light (1D.3, accepted).** The jewelled channel stays in place.
   Drive one clockwise wave of twelve whole glyphs from `checkpointHold` or
   `goalHold`. Each glyph flares, dips and settles. The simulation runs at
   120 Hz. Checkpoint capture takes 36 ticks (0.3 s) and settling at the goal
   takes 48 ticks (0.4 s). Completion adds a brief pulse.

   - A first capture lights dark runes blue. A recapture starts from dim violet
     and follows the same blue wave. Interruption restores the prior state.
     The previous respawn stays active until the new capture succeeds, then
     fades to dim violet. Count each visited checkpoint only once.
   - Fill the goal inscription with gold as the ball settles. On completion,
     the twelve glyphs turn green and pulse gently above the steady glow.
   - Feed emission from lit strokes and gems into [bloom](#pr-1e). Preserve
     dark cuts and legibility in shadow. The ball occludes the carved surface.
   - Use the floor visibility mask for carvings and inlays. Beacons may show
     in fog, stay below the glass and remain occluded by intervening geometry.

**Check.** Reproduce the 1B.4 gravel overlap across the cup rim and an arrow
with both a generated patch and an authored disk. Repeat at the start and a
checkpoint. Check slow entry, fast fly-through, stopping and hopping across
joints. Compare the braking zone with the physical material at two resistance
settings. Verify distinct, repeatable phrases and all three checkpoint states.
Capture, interrupt, switch, revisit, die and respawn. Check the win cue and
beacons in fog. Review at 30 and 60 FPS, both zoom limits and phone size in
both cameras. At distance, prioritize direction and the advancing lit sector.
At close range, each carving should be legible.

### PR 1E

**HDR bloom (accepted in #15).** [ScenePass](../src/render/scene_pass.cpp) renders
linear HDR colour to `RGBA16F` with an sRGB fallback. Rune strokes, gems, lava
cracks and soft beacon cores contribute emission. The lower shaft receives warm
light from the lava pool.

1. **Scene and composition.** Extract bright areas, downsample and add the
   upsampled glow to the scene before highlight compression and display encoding.
   The HUD stays outside the bloom pass.
2. **Mobile cost.** Use three bloom levels at 1/4, 1/8 and 1/16 of the frame
   dimensions. Prefer `B10G11R11_UFLOAT` with `RGBA16F` as fallback. The
   [reference measurements](frame-budget.md) support keeping this pass enabled.

**Check.** Compare idle, capture and completion under shadows at both zoom
limits. Check glow on stone and the ball, beacon occlusion and lava in fog.

### PR 1F

**Scope · small rendering optimizations.** Keep the same native image,
physics, renderer architecture and Android gameplay cap. The detailed
[`v0.15.0` GPU capture](frame-budget.md) attributes about 78% of the Samsung
work to floor and inner walls. Treat the following as separate experiments.
Hardware and scene coverage determine whether each one pays off.

1. **Opaque draw order.** In [BoardRenderer::draw](../src/render/board_renderer.cpp)
   submit the visible ball, inner walls, frame and wall tops before the floor.
   Use the existing opaque depth test so covered floor fragments can be rejected
   early. Keep all surface ranges exactly once, including pit walls and lava.
   Preserve the sky-only path, sky, additive glow and translucent beacon ordering.
   Leave shadow casters and reflected lighting alone. Compare both cameras at
   both zoom limits, wall contacts, a fall, coplanar seams, wireframe and fog.
   Reject the change if equal-depth ties become visible or GPU cost regresses.
2. **Fully shadowed masonry.** In [lightFinish](../assets/shaders/surface_light.glsl)
   evaluate direct visibility once at the final receiver position, after plant
   displacement. In [masonry.glsl](../assets/shaders/masonry.glsl) skip only
   the `reliefLight` trace when that direct contribution is exactly zero.
   Keep the view-ray hit, surface normals, ambient occlusion, reflected light,
   lava light and every sample in penumbrae. Check grazing light, mortar,
   fillets and the shadow moving over a curved wall. Verify that there is no
   extra shadow-map lookup or loss of the existing lava fast path.
3. **Grass trail bounds (conditional).** [Grass pressure](../assets/shaders/garden.glsl)
   already checks four groups of eight segments. Test a single conservative
   union of the active, width-expanded boxes before iterating those groups.
   Preserve per-group checks and the segment crossing each boundary. Keep CPU
   and GLSL `Scene` layouts in sync. A short trail can make the extra test
   slower. Skip this change if the benefit is within noise or needs a larger
   redesign. Test no trail, a long roll, a sharp turn, a landing and recovery.
   Scripted marker views clear the trail in [renderer_checks.cpp](../src/app/renderer_checks.cpp).
   Use actual moving contacts for the decision.

**Review per change.** Compare before and after with seed 913, the same viewport,
poses, lighting and warm-up. Compare matched frames and full GPU median/P95,
plus the affected pass when timestamps are available. Alternate runs to check
noise. Keep only repeatable wins without visible changes and record missing
hardware coverage. A capped FPS counter alone cannot establish savings.
Keep experiments and their timings in the PR. Refresh the canonical frame
budget only at a tag or by explicit request. Wait for owner review between
commits. Continue with [2A](#pr-2a) even if an experiment is dropped.

Larger culling changes, different sample counts, lower precision, graphics
profiles and resolution changes stay in [8A](#pr-8a).

## Stage 2 · Mutable surfaces

### PR 2A

**Irregular pits on a fixed board.** Prove the shape once across all consumers before
introducing real-time swaps. The generator draws each pit as one outline and never merges
pits. Only a meteorite next to a pit extends its outline. Retain explicit circular fixtures and Classic coverage.

1. **Shape and simulation.** A proposed 2D signed distance field (SDF) combines a few
   seeded lobes into one footprint. Extract a shared opening, rounded lip, throat,
   shaft and lava surface. Keep sphere contacts on the real triangle mesh. Replace
   circular assumptions in [BoardMesh](../src/board/mesh.cpp), validation and the
   lava-contact test. A fast ball may still cross an existing pit. Only direct meteor
   hits use the instant death rule.
2. **Geometry checks.** Validate shared edges, normals, winding, clearance at the
   narrowest throat and safe transitions through concave joins. Recheck each inset
   contour when a neck splits or disappears. Remove unusable floor islands and thin
   bridges without cutting protected ground. An SDF alone gives no mesh guarantee.
3. **Light and heat.** Update [cracks and heat sources](../src/view/lava_light.cpp),
   [lava light](../assets/shaders/lava_light.glsl), shaft occlusion and
   [refraction](../assets/shaders/heat_haze.frag). Clip to the union. Approximate
   lighting with weighted sources if useful. Prevent bright double illumination,
   duplicate cracks and order-dependent overlapping haze draws. Use the same XY fog
   lookup from floor to lip to shaft to lava. Blend the rim from living turf through
   dry straw to scorched ash and embers. Keep the lethal edge easy to distinguish
   from the surrounding burned ground.

**Check.** Use a circle, tangent pair, figure eight, concave chain, narrow neck and
near-wall cut, each as one outline. Sweep relief and approach speeds. Compare the collision
boundary, shadows, lava contact and visible outline. Keep the existing seeded maze
tests meaningful. Inspect a pit of a complex outline in a grazing view and during a fall.

### PR 2B

**Replace geometry during a live attempt.** Start with repeatable scripted changes.
Keep random strikes out of normal play until warnings and safety checks are ready.

1. **World revision.** Prepare replacement geometry, collision index, materials,
   hazard data and drawing data from one snapshot. Reuse unaffected relief, pattern
   and wall data where valid. Publish on a simulation tick. Discard obsolete work
   after restart or a newer revision. Preserve motion, spin, capture state, timer,
   checkpoint, trail on surviving grass and fog on the same board.
2. **GPU lifetime.** The existing [mesh upload](../src/render/board_renderer.cpp) waits for
   device idle. Avoid that wait on each impact. Account for vertex data, descriptor
   bindings and in-flight readers. Retire replaced resources after completion. Update
   contact shading, lava sources and shadows with the same revision. Check that
   a visual collapse never shows support that collision has already removed.
3. **Visibility.** [VisibilitySystem](../src/view/visibility.cpp) caches the polygon by
   origin. [VisibilityMask](../src/render/visibility_mask.cpp) currently clears both channels
   after `setMesh`. Refresh the polygon and GPU vertices when the occluding contour
   changes even if the ball stays still. Recompute direct sight in R, retain age in G
   and continue normal decay. Render current geometry with remembered brightness.
   A floor-only change leaves wall sightlines intact. A new attempt clears memory.

**Check.** Change a pit under a stationary camera, then add and remove a scripted
occluder with an unmoving ball. Verify immediate sight changes, gradual fading behind
the new obstruction, Never and Instant, untouched unknown space and no global reveal.
Stress swaps during resize, pause, restart and Android surface recreation. Compare
frame-time spikes, validation messages and resource growth against the unchanged board.

## Stage 3 · Meteorites

### PR 3A

**Repeatable scheduling and route safety.** Run scenarios without enabling harmful
random events in normal play. Review candidate acceptance before adding the spectacle.

1. **Scheduler.** Separate the layout seed, candidate sequence and cosmetic randomness.
   Store the type, shape, location, warning start and impact tick for every scheduled
   event. Allow multiple warnings, impacts and animations to coexist. The original
   single `lastImpact` cannot represent a wave. Honor pause, grace and restart.
2. **Route validation.** Apply the [route rules](#a-route-through-a-changing-board).
   Start from [maze generation](../src/generator/maze_layout.cpp). Preserve initial reachability
   and the existing 1,000-seed sweep. Move the 12–16 static hazard assertion to Classic
   when modes ship. Test the actual ball radius, wall feet and clearance along edges,
   including a ball resting against a wall. Validate a checkpoint before making it
   the future spawn while a wave is pending.

**Check.** Use two parallel exits where either strike alone is safe and both together
trap the player. Reject the conflict. Test a closure preceding a rescue breach, the
reverse order, a legitimate isolated side branch, a route starting away from the goal,
a moving ball entering a pocket and a save change between warning and impact. Compare
event traces at different frame rates with the same inputs. Report accepted and rejected
candidates and the reason for each rejection.

### PR 3B

**Playable meteor waves and physical impacts.** Expose the new rules in the menu.

1. **Mode and timing.** Keep a Classic static-pit option. Dynamic begins with untouched
   terrain and zero pits. A peaceful Garden preset is proposed. Start the opening wave
   only after departure. Follow with individual strikes. An Off setting stops new
   threats while keeping existing damage and, once available, cooling. Keep scheduled
   warnings consistent with changes to settings. Apply changes that regenerate the
   board explicitly at a new attempt.
2. **Warning and impact.** Distribute candidates across the arena. Neither hunt the
   player nor impose an exclusion zone around the ball. Respect protected altar
   footprints, walls and valid routes. Show the exact irregular boundary, a shrinking countdown
   and a descending streak. Make nearby threats readable against turf, ash and fog.
   Keep unknown terrain hidden. Distant impacts may be felt. A first visible, safe
   demonstration is a playtest option. Preserve both the place and the meaning
   of each warning.
3. **Loss and shock.** At impact, apply the [one-outcome rule](#one-impact-one-outcome).
   Direct hits kill immediately, including during a hop. Show a short impact flash
   and destruction cue. Ordinary lava falls retain their descent. Avoid duplicate
   death or capture events. Outside the danger area, apply separate radial push and
   vertical surface shock, attenuated by distance and strike size. Only a supported
   ball inherits a floor kick. Limit overlapping impulses to keep the ball contained.
   Respect vibration settings, keep nearby impacts distinct from rolling feedback
   and preserve screen alignment in Behind Glass.

**Check.** Test just inside, on and outside the warning edge, grounded and airborne.
Test a death during the wave, grace, pause, zoom, overlapping pulses and a pending
restart. A missed strike must never be replayed as an unwarned hit on resume.
Check a real controller and phone when available. Verify no vibration with feedback off.

## Stage 4 · Destructible maze

### PR 4A

**One subtraction rule for all raised obstacles.** First apply it to interior stone.
In 5B apply it to whole basalt columns and use their surviving exterior for route
and sight checks. The minimum area for masonry shards applies only to masonry.

1. **Target and cut.** Begin with the proposed Big-only wall targeting toggle.
   Exclude the outer frame. Subtract the potential crater footprint from the obstacle
   in board XY. Leave traversable scorched rubble. Never open lava on this strike.
   A later strike can target the floor once exposed. Defer overlapping candidates if
   their future target kind cannot be shown truthfully.
2. **Clean up the remaining solid.** Remove small disconnected pieces, long thin
   slivers, narrow necks and spikes. Area alone misses long shards. A proposed
   morphological opening erodes, then dilates the remnant with a disk. Intersect
   the result with the remnant to prevent growth. Smooth exposed ends and wall feet.
   Check fragments again and avoid ball-wedging slits. Permit a partial notch in a
   thick obstacle. A genuine passage needs rolling clearance including both fillets.
3. **Rebuild the outline.** Derive collision, visible stone, [wall footprints](../src/board/wall_footprint.cpp)
   and the clipped XY occlusion segments from the same surviving solid. Remove buried
   edges where obstacles meet. The sight algorithm expects segments without crossings.
   Update shadow casters, contact shading and sight, including on stationary frames.
   Keep explored ages.

**Check.** Cut a straight section, a rounded end, a T-junction and a branch touching
the frame. Check two substantial remnants joined by a thin strip. Breach a wall,
then hit its rubble and get lava only on the second strike. Verify death on the floor
side of a wall warning and survival outside it during extra fragment cleanup. Test
the widest ball through every opening advertised as a route.

## Stage 5 · Volcanic terrain

### PR 5A

**Heat, cooling and walkable basalt.**

1. **Thermal state.** Randomize heat to stagger cooling. Keep strike frequency and
   cooling speed independently adjustable. Overlaps count area once. A new floor
   strike can reheat a pool. Compare whole-pool mixing with bounded local reheating
   on long chains before fixing a model. Repeated hits at one end should not
   indefinitely renew distant lava by accident.
2. **Solidification.** Keep the pre-quench state clearly lethal. At the playable
   transition remove lethal contact, red emission, reflected lava light and heat
   shimmer together. Replace the shaft with a shallow matte basalt bowl, coarse
   haptics and a rough physical material. Preserve a legible distinction between
   cooling lava and safe rock. Resolve a ball in the shaft before inserting solid
   geometry through it. Recheck the exit slope, contact and rolling route.
3. **Persistence.** Existing basalt can be struck again. Scorching survives cooling.
   Record newly burned area once and current molten area separately for stage 6.

**Check.** Cover unequal overlapping pools, long chains, new heat during quench,
a falling ball, grace and paused clocks. Cross a cooled basin in both directions.
Test low tilt, high resistance and maximum relief. Repeat opening and cooling on
the same spot and confirm old lights, cracks, heat sources and collision disappear.

### PR 5B

**Raised columnar basalt, repeated destruction and difficulty controls.**

1. **Raised outcome.** Some hot, large or merged pools may grow into a mass following
   the former pool footprint. Vary the heights of individual hexagonal columns slightly.
   Keep the top below the actual virtual glass and high enough to block the supported
   jump and shock envelope over adjacent terrain. Check
   tilt and local relief. Choose a walkable bowl if growth traps the ball, intersects
   it, exceeds the height budget or invalidates a required route.
2. **Obstacle behavior.** Use a shared hex grid fixed to the board. Try 0.50–0.60
   metres across flats. Remove whole
   columns on a hit, regroup and reuse 4A for clearance, routes, collision and sight
   along the new exterior. Preserve intact single columns unless they create traps.
   Keep direct damage inside the warning. Extra cleanup leaves safe crust or debris.
   A later floor strike can melt it. Test isolated columns and contacts with the frame.
3. **Difficulty.** Offer beginner-to-hard presets or a slider backed by independent
   advanced settings for opening count, interval, large-strike chance, warning time,
   shock strength, cooling speed, raised outcome chance and wall targeting. Preserve
   Classic. Aim for increasing pressure that levels off. Keep the route rules at
   every difficulty. Measure actual concurrent pits and route length over long runs.

**Check.** Replay the cycle pool → raised mass → partial breach → solid rubble →
new pool. Test a thin neck, two large survivors and a late strike near the glass
height limit. Inspect path feasibility through and around the survivors. Let the
simulation run far past a normal completion time. Look for resource growth, a runaway
event backlog or excessive shortcutting even when the surviving wall area is large.

## Stage 6 · Atmosphere

### PR 6A

**Make permanent damage and transient heat independently visible.**

1. **World signals.** Derive cumulative devastation from the union of burned ground
   and persistent structural damage. Derive current volcanic activity from live heat,
   open lava and recent impacts. Calibrate them against actual run lengths. All
   burnable ground may eventually be scarred. Altars and their protected garden
   borders survive. A route must remain even during peak activity.
2. **Local life and particles.** Place small butterflies, bees and pollen over living
   vegetation. Let nearby insects scatter as the ball passes. Keep a few around
   surviving refuges. Introduce drifting ash in damaged areas and rising sparks near
   molten pools, moving against gravity in board coordinates. Anchor height to local
   terrain, depth-test against walls and apply the sight mask. Cull distant agents
   and avoid transparent effects revealing unknown rooms.
3. **Light, sky and fog.** Preserve neutral direct light and the sky brightness control.
   Let ash, a warm horizon and subtle shadow fill follow the world signals. Reduce
   color in scorched vegetation while keeping the football, ritual colors, warnings,
   molten reds and safe basalt distinct. Preserve the established fog curve. Apply
   any final color transform once across ordinary and refracted pixels. The existing
   [HeatPush](../src/render/scene_pass.cpp) uses the full 128-byte budget. Review data layout
   before extending it. [presentColor](../assets/shaders/heat_haze.frag) sees RGB
   only. Perform material-specific treatment while material identity is available.

**Check.** Compare identical views of an intact garden, the opening storm, hot ruins,
cold fully scarred ruins and renewed activity over the same damage. Check both cameras
and zoom limits, bright and dim skies, fog memory, occluded particles and haze on/off.
Verify readability on a small screen and measure sustained performance.

## Stage 7 · Football detail

### PR 7A

**Cancelled.** The [development plan](roadmap.md) replaces the football with a wooden ball. This was originally 1F. The current
ball is sufficient to test new surfaces, impacts and atmospheric effects.

1. **Football.** Render 12 pentagons and 20 hexagons with rounded, recessed seams,
   slightly convex panels and fine grain. Start with analytic bump mapping. Preserve
   the turquoise panel, physical sphere and independent angular motion. Keep
   `football.glsl` shared by the visible ball
   and its reflected light.

**Check.** Follow seams between white panels during rolling and hopping. Check
the rotating highlights, contact shadow and reflected colors at both zoom limits.

## Stage 8 · Performance and graphics profiles

### PR 8A

**Former graphics PR11 and former 7A, on hold.** Start with the measured
outcomes of [1F](#pr-1f). Android gameplay currently targets 30 FPS. Revisit
sustained 60 FPS once the core mechanics are playable. Update the [frame budget](frame-budget.md) at
release tags and on explicit request. Record per-device CPU and GPU timings,
amortized event costs and the last measured revision for unavailable devices.
Test camera culling first, then assess any additional savings from fog culling.
Preserve off-screen shadows, indirect light, fog memory and beacon occlusion.
Keep native resolution and current shading in Quality. Consider simpler shaders
and dynamic resolution for low-end hardware in Performance only.
Use Windows, Steam Deck and Android results to tune a live slider from
Performance to Quality. Keep Balanced if measurements justify the extra step.
See the [graphics profile proposal](rendering-plan.md#pr11--производительность-и-профили-графики).

**Findings from `v0.15.0` (`ad8f0f3`, seed 913).**
On the reference Samsung (Xclipse 920, `1080×2316`), the 3-level quarter-res
`B10G11R11` bloom is cheap (`0.456 ms` at 60 Hz, `0.604 ms` at 30 Hz,
`0.017 ms` on RTX 5090). Do not disable bloom first. Roughly **78%** of mobile
GPU time sits in `floor` (`9.160 ms`, 53%) and `inner_walls` (`4.364 ms`, 25%),
and moving poses run only ~`1.1–1.7 ms` over the `16.67 ms` 60 FPS target.
On the CPU side, `VisibilitySystem` takes `3.4–4.6 ms` when moving over
`1,818` outline segments, so stages 2–4 must keep the outline count bounded.

**Later experiments.** Use the [1F](#pr-1f) results to avoid repeating
completed tests. Keep these higher-risk changes separate from 1F.

1. **Masonry.** Benchmark a separate height texture for cache locality. Compare
   the current 16 view steps and up to five light samples with 6–8 coarse
   steps, 1–2 refinements and about three shadow samples. Check grazing
   silhouettes, mortar, near-normal views and distant zoom for discontinuities.
2. **Floor.** Most lawn pixels skip `carvingHit`. For altar relief compare
   the 12 + 4 sample path with 6–8 steps, bisection and flat-top early exits.
   Test 4–5 tap PCF and mobile `mediump` separately. Check moving shadows for
   banding and precision loss before considering them in any profile.
3. **Performance profile fallback.** If needed, compare normal/bump mapping
   with parallax for masonry, altars and layered garden materials. Keep
   shadows, bloom and lava lighting. Preserve the original Quality profile.

**Check.** Compare the same warmed-up scene and trajectory across profiles. Verify
that switching preserves the run, camera, fog memory and hazard readability.

## Stage 9 · Sound

### PR 9A

**Gameplay audio.** Use the same gameplay events as haptics for rolling on different
surfaces, collisions, landings and meteor impacts. Give nearby strikes a distinct
warning and let distant impacts rumble beyond the camera view.

**Check.** Verify that rolling sounds change with the surface, stop at takeoff and
resume on contact. Listen for one impact per landing and clear warnings during a
wave. Check that all hazards remain readable with sound muted.

## Tuning and open choices

The following values preserve useful starting points from the summary and discussion.
They are **proposals for measurement**. Record results before treating them as defaults.

| Subject | Starting point | What decides acceptance |
|---|---|---|
| Opening wave | First departure + 6–8 s, 8–12 strikes across 30 rooms in roughly 2–3 s | Derive spacing from count and duration. Independent 0.25–0.45 s gaps can exceed that window |
| Later strikes | Off or 5–60 s, initially 16 s, about 75% small and 25% big | Pressure, accepted strike rate and whether the player has time to explore |
| Warning and grace | 1.6 s small, 2.4 s big, about 3.5 s after respawn | Escape at normal speed, visibility in both cameras and no hidden deadline |
| Shock | Strongest just outside the outline, fade over several ball radii | A clear hop with no repeated airborne lift, wall escape or constant rumble |
| Pit geometry | 2–4 lobes, smooth union near 0.40 board units, 8 lip bands | Usable throats, stable normals, continuous contacts and render cost |
| Breach | Existing wall width 0.36 units, aim for a clear 1.90-unit lane when feasible | Check full swept clearance. The original 1.35 leaves 0.275 per side |
| Masonry cleanup | Try minimum thickness 0.36–0.45 units and area 0.25–0.50 square units | Preserve substantial pieces, remove thin shards and avoid unplayable slots. Whole basalt columns use the 5B rule |
| Maze complexity | Compare the original 30% per-hit shortcut and 55% remaining wall area ideas | Track cumulative start/save-to-goal routes as well. Neither heuristic guarantees playability |
| Thermal lifetime | Try 0.55–1.45 times an independent nominal lifetime | Test localized reheating, long chains and pool count at several intervals |
| Cooling and motion | 2 s warning surge, 0.8 s quench, 0.28 s collapse, 0.35 s growth | One clear gameplay transition with consistent support, shadows, effects and lethal state |
| Basalt profile | Explore 1.8–2.2 m for tops | Verify actual glass clearance and reachable height. A 20° basin is unsafe to assume climbable at 5° maximum tilt |
| Atmosphere | Try 128–192 nearby agents, subtle warm fill and selective loss of saturation | Measure overdraw, movement, visual noise and signal clarity on the phone |

**Resolve at the relevant review.** Choose the safe fallback for a late route conflict
in 3A, the Garden preset and handling of in-flight
warnings when switching Off in 3B, the heat mixing model in 5A and difficulty presets
in 5B. Document the range of physics settings for which rollability has actually been
verified. Keep these choices separate from the agreed impact rules.

## Review and verification

- **Before a commit.** Use the numbered items as suggested review boundaries. Report
  the stage, PR label, completed work, checks, manual scenario and remaining work.
  Present the build or evidence and wait for the owner's approval before committing.
  Keep the same review rhythm between PRs. A request to push authorizes a push only.
- **Before a merge.** Follow [development rules](development.md) and
  [GitHub checks](github.md). Include current master and pass required checks on the
  final revision. Follow the repository merge workflow only when requested. Release
  tags and publishing require separate authorization.
- **During implementation.** Keep [code reference](code-reference.md),
  [controls](controls.md), [testing](testing.md) and relevant design notes current in
  the same change. Record the actual branch, commit, validation and unresolved issues
  in the PR. Keep generated captures and logs under `out/`.
- **Evidence.** Compare the same seed, control trace, camera and viewport before and
  after changes. Use seed 913 for an existing visibility reference and add small
  designed fixtures for topology changes. Log maximum impact-frame time alongside
  median and P95, CPU preparation, upload stalls, GPU time when available and memory
  after repeated swaps. The suggested 0.2 ms flood, 3–5 ms rebuild and 60 FPS are
  hypotheses until measured on target hardware. At 60 FPS a frame takes 16.67 ms.
- **Platforms.** Build and test on Windows, Linux for Steam Deck and Android according
  to [building](building.md). Include manual device results when available. Distinguish
  virtual controller tests, desktop GPU checks and compilation from hardware playtests.
  Record any missing coverage explicitly.

The following Windows checks run from the repository root with the documented prerequisites installed.

```powershell
python -B tools/check_project.py
python -B -m unittest discover -s tests -p "test_*.py" -v
.\tools\format-code.ps1 -Check
.\tools\build-windows.cmd
ctest --preset windows-debug
.\out\build\windows-debug\VulkanTest.exe --smoke
.\out\build\windows-debug\VulkanTest.exe --renderer-checks
```

Use the manual cases in each PR alongside these checks. Extend the deterministic
renderer scenarios as features land. A successful smoke run alone cannot establish
gameplay fairness, acceptable haptics or sustained frame rate.
