# Emberfall

Emberfall is a C++23 engine and scene workshop for *The Lantern Reach*. Two explorers work through a shuttered observatory by holding relays, aiming lanterns, moving counterweights and riding powered decks. Play solo by switching explorers or invite a second player over IPv4.

![The Prism Gallery rendered by Emberfall](docs/media/prism.png)

## Play The Lantern Reach

Install CMake 3.25+, Ninja, Python 3.10+, a C++23 compiler, Vulkan 1.3 headers and loader, and glslang. On macOS arm64, use MoltenVK. On Linux x86-64, use a Vulkan-capable GPU driver and SDL's X11 development dependencies. The diagnostic package bundles the Vulkan loader and MoltenVK on macOS.

```sh
make doctor
make test FRONTEND=OFF BUILD=build-core
make game
make editor SCENE=assets/levels/01-aperture.scene
make package-game
```

WASD moves, Space jumps, E uses a mechanism, Tab switches explorers, and F toggles following. The gamepad bindings and LAN instructions are in the [play guide](docs/PLAY.md). For editor controls, see the [workshop guide](docs/WORKSHOP.md).

## Engine notes

The runtime advances a generation-checked archetype world at 60 Hz. The Vulkan renderer records a directional and local shadow atlas, tiled opaque HDR lighting, temporal resolve and additive effects. The editor records validated scene transactions, recovers undo history and spawns an isolated play world. A versioned catalog tracks prefab inheritance and textured and skinned glTF assets through cooking. The network host owns puzzle state and publishes bounded quantized snapshots.

- [glTF import and editor placement](docs/GLTF.md)
- [Architecture and source walkthroughs](docs/ARCHITECTURE.md)
- [Engineering studies](docs/STUDIES.md)
- [Architecture decisions](docs/DECISIONS.md)
- [Editable diagrams and SVGs](docs/DIAGRAMS.md)
- [Experiment plan](docs/EXPERIMENT_PLAN.md) and [reproduction commands](docs/REPRODUCIBILITY.md)
- [Methods and provenance](docs/BIBLIOGRAPHY.md)
- [Measured portability diagnostic](docs/DIAGNOSTICS.md)
- [Current build and gate status](docs/BUILD_STATUS.md) and [capability coverage](docs/COVERAGE.md)

The 36-level campaign spans six districts and keeps Aperture, Prism Gallery and Meridian as the opening. Press H for a room hint, R to restore the last beacon, or Tab to switch explorers in solo play. The chapter menu shows unlocked maps. The settings menu offers Solo timing assist.

- [Campaign level bible and intended solutions](docs/CAMPAIGN.md)
- [Campaign runtime and verification](docs/CAMPAIGN_RUNTIME.md)
- [GitHub releases](https://github.com/Aneesh495/emberfall/releases)

The release is a campaign prerelease. See the release evidence for packaged playback and network diagnostics. Physical two-machine LAN and dedicated Linux GPU acceptance remain open.
