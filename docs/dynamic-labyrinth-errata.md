# Dynamic Labyrinth and Volcanic Metamorphosis — errata and delivery guide

**Design baseline** · VulkanTest `0.10.0`, master `f17b08a` after AI-10 lighting.

**Source** · *Dynamic Labyrinth & Volcanic Metamorphosis — 5-PR Summary Plan* (`dynamic_labyrinth_plan_summary.md`).

**Status** · See the [progress table](#progress) for current work and the next review.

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

| Stage | Item | Work | Status |
|---|---|---|---|
| 1 | [1A.1](#pr-1a) | Hop input and supported launch | Accepted, merged in #11 (`7be69a8`) |
| 1 | [1A.2](#pr-1a) | Run timer and skull loss counter | Accepted, merged in #11 (`af29c50`) |
| 1 | [1B.1](#pr-1b) | Build-time turf texture, mipmaps and rendering | Accepted and committed (`217e12c`) |
| 1 | [1B.2](#pr-1b) | Grass variation, clover and flower clusters | Accepted and committed (`64c5ac5`) |
| 1 | [1B.3](#pr-1b) | Visited checkpoint counter and rings | Accepted and committed (`76c55c2`) |
| 1 | [1B.4](#pr-1b) | Gravel, glass pebbles and material edges | Accepted and committed (`696384e`) |
| 1 | [1B.5](#pr-1b) | Recovering grass trail and landing marks | Accepted, included in AI-12 |
| 1 | [1C.1](#pr-1c) | Masonry, thicker perimeter, ground and wall junctions, parallax evaluation | Planned |
| 1 | [1C.2](#pr-1c) | Protected ritual stone circles | Planned |
| 1 | [1C.3](#pr-1c) | Unique runic addresses, light and capture progress | Planned |
| 1 | [1D.1](#pr-1d) | Football panels and seams | Planned |
| 2 | [2A](#pr-2a) | Irregular and merged pits | Planned |
| 2 | [2B](#pr-2b) | Live geometry changes and fog preservation | Planned |
| 3 | [3A](#pr-3a) | Event scheduling and route safety | Planned |
| 3 | [3B](#pr-3b) | Meteor waves, warnings and impacts | Planned |
| 4 | [4A](#pr-4a) | Destructible walls | Planned |
| 5 | [5A](#pr-5a) | Cooling and traversable basalt | Planned |
| 5 | [5B](#pr-5b) | Basalt masses and difficulty settings | Planned |
| 6 | [6A](#pr-6a) | Atmosphere and local effects | Planned |
| 7 | [7A](#pr-7a) | Performance and graphics profiles | On hold |
| 8 | [8A](#pr-8a) | Gameplay audio | Unscheduled |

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
Phone and Steam Deck hardware checks remain open. The transition into masonry
at wall bases belongs to 1C.1.
The owner spotted gravel under the goal markings and pebbles cut by the cup rim.
Address this with the protected circle footprints in 1C.2.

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
The owner accepted the trail and approved the complete PR 1B for merging.

## Eight stages and fourteen proposed PRs

Read the [shared rules](#shared-rules) before starting a PR. Stages 1–6 cover the
dynamic labyrinth in twelve PRs. Stages 7 and 8 each have their own scope
and acceptance checks. Either can proceed independently of the other. Their timing
and final PR breakdown remain open.

| Stage | PR | Depends on | Playable or inspectable result | Original scope |
|---|---|---|---|---|
| 1 · Living garden | [1A](#pr-1a) | AI-10 | Hop on every input type, run clock and loss counter | 1 |
| 1 · Living garden | [1B](#pr-1b) | 1A | Turf, gravel, legible surfaces and a recovering grass trail | 1 |
| 1 · Ancient stones | [1C](#pr-1c) | 1B | Masonry and ritual circles with runic addresses | 1 |
| 1 · Football | [1D](#pr-1d) | 1A | Detailed football with recessed seams, independently deferrable | 1 |
| 2 · Mutable surfaces | [2A](#pr-2a) | 1C | Play a fixed board with irregular, merged pits | 2 |
| 2 · Mutable surfaces | [2B](#pr-2b) | 2A | Change a board during a run using scripted events, preserving fog and play state | 2 |
| 3 · Meteorites | [3A](#pr-3a) | 2B | Inspect repeatable candidate events and route decisions in test scenarios | 2 |
| 3 · Meteorites | [3B](#pr-3b) | 3A | Play the opening wave and later floor strikes, including death and shock | 2 |
| 4 · Destructible maze | [4A](#pr-4a) | 3B | Breach interior walls and see through the gap immediately | 3 |
| 5 · Volcanic terrain | [5A](#pr-5a) | 4A | Watch pools cool, cross rough basalt and reopen it with a new strike | 4 |
| 5 · Volcanic terrain | [5B](#pr-5b) | 5A | Raise, split and erode basalt masses using the wall rules | 4 |
| 6 · Atmosphere | [6A](#pr-6a) | 5B | Garden life, ash, sparks and lighting respond to damage and current activity | 5 |
| 7 · Performance and graphics profiles | [7A](#pr-7a) | AI-10 and device measurements | Switch graphics profiles during a run | Former PR11, on hold |
| 8 · Sound | [8A](#pr-8a) | Ball contacts and 3B meteor events | Hear surface changes, collisions, nearby warnings and distant impacts | New |

A campaign with increasingly difficult boards, a minimap and a GPU physics rewrite
remain outside this roadmap.

## Changes to the five-PR summary

| Original assumption | Current decision or correction |
|---|---|
| One PR per feature group | Six stages cover the original concept, with separate stages for graphics profiles and sound. Each stage can span several PRs. |
| A timer and a stone goal cup | Count lost balls with a skull. All three marker types become protected ritual circles with directional runes. |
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
| Outer frame, start, goal, any checkpoint | Protected | Reject damaging candidates, including their edge effects |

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
has to work. Protect the physical circles even when they become unreachable.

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
   release in [BoardSimulation](../src/board_simulation.cpp). Space hops, C remains
   Neutral. Use left click on the field and West on both gamepad strategies (Square
   or X). Keep right drag, zoom, neutral, menu navigation and motion flicks. The touch
   HUD includes a Hop button. Handle UI capture, held buttons,
   pinch, focus loss and device changes. Consume one request once even when a render
   frame spans several physics ticks. Avoid stacking a simultaneous flick and button.
2. **Run HUD.** Apply the [run rules](#run-state-and-ownership). Show `MM:SS.d` and a
   simple skull with a cumulative loss count. Attempts are unlimited. The existing
   `respawns` increases at respawn, so count the death when it occurs. Make the
   distinction observable during the death animation.

**Check.** Extend `InputContractChecks`, `UiInputChecks` and `BoardChecks`. Verify one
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
   visited/total. Idle checkpoints have one dim violet ring before the first capture
   and two after it. Each capture fills the inner ring with a bright violet arc
   over 0.2 seconds. The thin outer ring stays dim until activation. Only the
   active respawn point turns blue. The history survives deaths and resets on a
   new run. Capturing a point again can move the
   respawn location without increasing the count. Checkpoints remain optional for victory.
4. **Gravel.** Replace the temporary rough finish with rounded pebbles in warm
   soil. Try 2–4% colored glass pebbles with subtle highlights and no emission.
   Use [FloorPattern](../src/floor_pattern.cpp) and explicit overrides for the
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

**Ancient stones.**

1. **Masonry.** Use warm fieldstone for interior walls and large dark granite
   blocks for the indestructible frame. Thicken the perimeter outwards to keep
   the playable area and passage clearances intact. Add the missing rounded
   transition from the floor to the perimeter. Inspect the junctions where
   interior walls meet the frame and blend their geometry and normals into it.
   Check for gaps and hard seams at both joints on flat and sloping ground.
   Blend grass or gravel into the stone along the base of both kinds of wall.
   Anchor stone identity in board XYZ so
   rounded ends, crowns and future cuts expose consistent material. In 4A give
   fresh cuts chips and scorched edges without aged moss. Compare relief from
   normals with parallax occlusion mapping at the same seed, tilt and zoom.
2. **Protected circles.** Fit segmented stone rings to the start hill, checkpoint
   pads and goal cup. Preserve smooth collision surfaces, radii and capture rules.
   Reserve the full visual footprint of each pad, including the centre, outer
   ring, progress groove and directional cues. Give it priority over both generated
   and authored gravel. Keep whole pebbles clear of the footprint by accounting
   for their radius. Blend the surrounding terrain outside the ring. Keep grass,
   flowers and trail marks clear of the engravings and the cup.
   Surround the rings with living vegetation protected through late-stage burning.
3. **Addresses.** Compose distinct sequences from the 24 Elder Futhark glyphs
   using the layout seed. Try a common prefix and a per-marker suffix. Retain
   addresses through restart, respawn and local rebuilds. Use reusable glyphs
   independent of the stone geometry. Light the symbols in sequence and fill a
   connecting groove continuously. Preserve four large directional cues, depth
   occlusion of beacons under the glass and the floor sight mask on engravings.

   | Marker | Direction and state |
   |---|---|
   | Start | Outward turquoise runes on the hill |
   | Checkpoint | Bidirectional violet runes, changing to blue when active |
   | Goal | Inward gold runes around the cup, clear completion cue |

**Check.** Verify material continuity at bends and junctions, readable progress
at phone scale, stable addresses and correct beacon visibility in fog.
Reproduce the 1B.4 overlap by running a gravel patch across the goal rim and
under an inward arrow. Check both cameras during capture and after victory.
No clipped pebbles, exposed terrain seams or vegetation should interrupt the
circle or its markings. Repeat at the start and a checkpoint.

### PR 1D

1. **Football.** Render 12 pentagons and 20 hexagons with rounded, recessed seams,
   slightly convex panels and fine grain. Start with analytic bump mapping. Preserve
   the turquoise panel, physical sphere and independent angular motion.

**Check.** Follow seams between white panels during rolling and hopping. Check
the rotating highlights, contact shadow and reflected colors at both zoom limits.

## Stage 2 · Mutable surfaces

### PR 2A

**Irregular pits on a fixed board.** Prove the shape once across all consumers before
introducing real-time swaps. Retain explicit circular fixtures and Classic coverage.

1. **Shape and simulation.** A proposed 2D signed distance field (SDF) combines a few
   seeded lobes into one footprint. Extract a shared opening, rounded lip, throat,
   shaft and lava surface. Keep sphere contacts on the real triangle mesh. Replace
   circular assumptions in [BoardMesh](../src/board_mesh.cpp), validation and the
   lava-contact test. A fast ball may still cross an existing pit. Only direct meteor
   hits use the instant death rule.
2. **Geometry checks.** Validate shared edges, normals, winding, clearance at the
   narrowest throat and safe transitions through concave joins. Recheck each inset
   contour when a neck splits or disappears. Remove unusable floor islands and thin
   bridges without cutting protected ground. An SDF alone gives no mesh guarantee.
3. **Light and heat.** Update [cracks and heat sources](../src/board_visual_geometry.cpp),
   [lava light](../assets/shaders/lava_light.glsl), shaft occlusion and
   [refraction](../assets/shaders/heat_haze.frag). Clip to the union. Approximate
   lighting with weighted sources if useful. Prevent bright double illumination,
   duplicate cracks and order-dependent overlapping haze draws. Use the same XY fog
   lookup from floor to lip to shaft to lava. Blend the rim from living turf through
   dry straw to scorched ash and embers. Keep the lethal edge easy to distinguish
   from the surrounding burned ground.

**Check.** Use a circle, tangent pair, figure eight, concave chain, narrow neck and
near-wall cut. Sweep supported radii, relief and approach speeds. Compare the collision
boundary, shadows, lava contact and visible outline. Keep the existing seeded maze
tests meaningful. Inspect a merged pool in a grazing view and during a fall.

### PR 2B

**Replace geometry during a live attempt.** Start with repeatable scripted changes.
Keep random strikes out of normal play until warnings and safety checks are ready.

1. **World revision.** Prepare replacement geometry, collision index, materials,
   hazard data and drawing data from one snapshot. Reuse unaffected relief, pattern
   and wall data where valid. Publish on a simulation tick. Discard obsolete work
   after restart or a newer revision. Preserve motion, spin, capture state, timer,
   checkpoint, trail on surviving grass and fog on the same board.
2. **GPU lifetime.** The existing [mesh upload](../src/board_renderer.cpp) waits for
   device idle. Avoid that wait on each impact. Account for vertex data, descriptor
   bindings and in-flight readers. Retire replaced resources after completion. Update
   contact shading, lava sources and shadows with the same revision. Check that
   a visual collapse never shows support that collision has already removed.
3. **Visibility.** [VisibilitySystem](../src/visibility.cpp) caches the polygon by
   origin. [VisibilityMask](../src/visibility_mask.cpp) currently clears both channels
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
   Start from [maze generation](../src/maze_layout.cpp). Preserve initial reachability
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
   player nor impose an exclusion zone around the ball. Respect protected circles,
   walls and valid routes. Show the exact irregular boundary, a shrinking countdown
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
3. **Rebuild the outline.** Derive collision, visible stone, [wall footprints](../src/wall_footprint.cpp)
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
   jump and shock envelope over adjacent terrain. Check the variable ball radius,
   tilt and local relief. Choose a walkable bowl if growth traps the ball, intersects
   it, exceeds the height budget or invalidates a required route.
2. **Obstacle behavior.** Use a shared hex grid fixed to the board. Try 0.50–0.60
   board units across flats, independent of the selected ball radius. Remove whole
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
   burnable ground may eventually be scarred. Protected circles survive. A route
   must remain even during peak activity.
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
   [HeatPush](../src/scene_pass.cpp) uses the full 128-byte budget. Review data layout
   before extending it. [presentColor](../assets/shaders/heat_haze.frag) sees RGB
   only. Perform material-specific treatment while material identity is available.

**Check.** Compare identical views of an intact garden, the opening storm, hot ruins,
cold fully scarred ruins and renewed activity over the same damage. Check both cameras
and zoom limits, bright and dim skies, fog memory, occluded particles and haze on/off.
Verify readability on a small screen and measure sustained performance.

## Stage 7 · Performance and graphics profiles

### PR 7A

**Formerly PR11, currently on hold.** Collect frame and GPU timings throughout the
labyrinth series on Windows, Steam Deck and Android. Use them to tune a live slider
from Performance to Quality. Keep Balanced if measurements justify the extra step.
See the [graphics profile proposal](rendering-plan.md#pr11--производительность-и-профили-графики).

**Check.** Compare the same warmed-up scene and trajectory across profiles. Verify
that switching preserves the run, camera, fog memory and hazard readability.

## Stage 8 · Sound

### PR 8A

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
| Breach | Existing wall width 0.36 units, aim for a clear 1.90-unit lane when feasible | Check full swept clearance. The original 1.35 leaves just 0.075 per side at radius 0.60 |
| Masonry cleanup | Try minimum thickness 0.36–0.45 units and area 0.25–0.50 square units | Preserve substantial pieces, remove thin shards and avoid unplayable slots. Whole basalt columns use the 5B rule |
| Maze complexity | Compare the original 30% per-hit shortcut and 55% remaining wall area ideas | Track cumulative start/save-to-goal routes as well. Neither heuristic guarantees playability |
| Thermal lifetime | Try 0.55–1.45 times an independent nominal lifetime | Test localized reheating, long chains and pool count at several intervals |
| Cooling and motion | 2 s warning surge, 0.8 s quench, 0.28 s collapse, 0.35 s growth | One clear gameplay transition with consistent support, shadows, effects and lethal state |
| Basalt profile | Explore 4.5–5.5 standard radii for tops, starting from a standard radius of 0.40 units | Verify actual glass clearance and reachable height. A 20° basin is unsafe to assume climbable at 5° maximum tilt |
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
