# Build status

Emberfall runs as a native game and scene workshop. The current acceptance scope is a diagnostic preview. The full reference platform is Linux x86-64 with a dedicated Vulkan GPU. The available hardware for native rendering checks is an Apple M2 using MoltenVK.

| Gate | Full status | Available evidence or missing work |
| --- | --- | --- |
| G01 Original engine | Unverified | Original C++ world, simulation, editor, renderer, cook and transport paths are in use. A final source and dependency audit remains. |
| G02 Playable product | Unverified | All three levels replay through the standalone game. Both impaired UDP test endpoints finish each level, and packaged native peers exchange real state on loopback. Full interactive packaged solo and two-machine playthroughs remain. |
| G03 ECS | Passed | One million seeded operations against an independent record model, stale entity checks and deferred removal. |
| G04 Scheduler | Unverified | Random graph and conflict checks, cancellation and four active workers. Broader race instrumentation remains. |
| G05 Rendering correctness | Unverified | Native synchronization validation and resize fixture pass for the implemented graph. sRGB and normal-map material readback, texture replacement, local shadows and temporal history exercise the Vulkan path. The full pass and device validation matrix remains. |
| G06 Rendering performance | Blocked | The November 7 M2 diagnostic measured 16.500 ms GPU median and 21.513 ms p99 for the synthetic graph at 1080p. The Linux reference GPU and full feature workload are outstanding. [Evidence](DIAGNOSTICS.md) |
| G07 ECS performance | Unverified | Separate one- and four-worker 100,000-entity diagnostic available. The reference CPU is not pinned. |
| G08 Physics | Unverified | Analytical linear contacts, momentum exchange, stack, tunneling, character steps and moving platforms are exercised. Convex and angular fixtures cover off-center impacts, rotated contacts and rolling. Mixed-shape manifolds, rotational sweeps and the complete reference workload remain. |
| G09 Content | Unverified | Catalog manifests, prefab rebuilds and scene cache reload are exercised. Static meshes, bounded PNG textures and single-skin glTF assets cook and render in both native programs. Asynchronous GPU resource streaming remains. |
| G10 Editor | Unverified | 1,000 edit operations, retained undo/redo after recovery, and separate play state are checked. Bounded prefab inheritance, clearing fields and placement undo/redo have fixtures. The full editor integration matrix remains. |
| G11 Animation and navigation | Unverified | Analytical skinning, imported clips, skinned cloth and collision-aware companion A* are available. General animation state transitions and companion integration fixtures remain. |
| G12 Networking | Unverified | All levels finish across two loopback endpoints under simulated impairment, including reconnect and duplicate event checks. A separate two-process packaged loopback smoke exercises authoritative snapshots and input. Packaged two-machine play remains. |
| G13 Replay and save | Unverified | Exact recorded command replay, revision checks, save migration and corrupt/truncated record rejection. Interrupted storage fault injection remains. |
| G14 Soak | Blocked | The full mixed eight-hour workload has not been run. |
| G15 Tooling | Unverified | The editor exposes raw pass timing, Vulkan image barriers, allocation totals, live collision bounds and source dependencies. The game exposes live co-op traffic and correction counts. A complete integrated tooling walkthrough remains. |
| G16 Semantic verifier | Unverified | The diagnostic verifier independently recomputes raw timing and rejects altered replay and duplicate events. Full coverage needs all mandatory workload artifacts. |
| G17 Platform and release | Blocked | The macOS arm64 package launches using bundled libraries. A clean Linux hardware release is outstanding. |
| G18 Completion | Blocked | Full acceptance and release remain open. |

The renderer currently uses an opaque instanced mesh path, three directional cascades and one six-face point shadow, tiled forward point lighting, and rigid-motion temporal anti-aliasing. Depth clustering, multi-light shadow allocation, image-based lighting, general translucent surfaces and skinned velocity remain. The additive effects pass draws GPU bursts and horizontal ground decals against opaque depth. The physics stress solver uses translating boxes and spheres. The solver also supports rotated convex shapes and opt-in angular response through its bounded single-witness path. The game controller has axis-aligned contacts and current-geometry navigation. The content pipeline cooks native scene and prefab data.


## Lantern Reach campaign gates

The engine gates above retain their original scope. The campaign adds a manifest, 33 additional maps, verified control traces and a native campaign playback profile.

| Requirement | Evidence and remaining scope |
| --- | --- |
| Campaign lineup | Thirty-six stable IDs and six ordered districts. The cooker checks source and output identity. |
| Puzzle completion | The route runner and standalone replay checker exercise all rooms. The supplied routes are deterministic diagnostics. Human difficulty results, alternate strategies and individual design acceptance remain open. |
| Standalone campaign | The release evidence records playback, map loads, renderer metrics and screenshots. |
| LAN | Authoritative loopback covers all maps and exercises two reconnects and a checkpoint reload in the finale. Physical two-machine LAN remains open. |
| Product verification | The campaign verifier checks exact tapes and packaged playthrough results. Release notes identify validation profiles and platform gaps. A dedicated Linux GPU and full-duration engine soak remain open. |
