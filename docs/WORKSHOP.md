# Scene workshop

Run `make editor SCENE=assets/levels/01-aperture.scene`. Use the left panel or click geometry to select a node. Shift-click extends the selection. Drag a selected object to translate it on X, or hold Y or Z while beginning the drag. Dragging a moving platform also translates its destination, preserving its travel path. G toggles 0.25 m snapping. WASD pans and the wheel zooms the viewport.

Choose an inspector row and press Enter or double-click to enter a replacement value. Press N to add a block. For a door or mirror, set kind and link ID in one edit, for example `door 10`. Enter size and color through the numeric fields. Parent IDs are accepted for decorative nodes. The validator rejects cycles, unsupported bounds, and references to incompatible devices.

Ctrl or Command with S saves the scene. Ctrl or Command with Z undoes a transaction, and Shift adds redo. F5 starts or stops play in a separate world. F6 pauses the play world, and F7 runs a single tick when paused.

Ctrl or Command with P saves the selection as a local prefab. Include every referenced parent and circuit source in the selection. V cycles the prefab browser, and I instantiates the current prefab with remapped IDs. A catalog placement binds a prefab to a stable scene ID range and tracks all ancestor sources. A variant inherits its base prefab's local IDs and may replace selected fields. Press I to place a resolved variant, or run the same placement transaction from the editor command line.

```sh
build/emberfall-editor --derive-prefab assets/levels/variant.prefab relay-stanchion.prefab
build/emberfall-editor --set-prefab-field assets/levels/variant.prefab 3 color "0.18 0.60 0.81"
build/emberfall-editor --place-prefab /path/to/workroom.scene assets/levels/variant.prefab 3 0 -1
```

`--clear-prefab-field` restores inheritance for that local node and field. Existing placed copies remain ordinary scene nodes. Catalog placements resolve from their source on each affected cook.

```sh
make cook
make package-game
```

F9 cycles the frame profiler, collision overlay, asset dependencies and the normal viewport. Page Up and Page Down select a recorded pass. The frame panel shows the latest image layouts, Vulkan stage and access masks in hexadecimal, and mip and layer counts. Timings come from the last retired slot. The allocated byte total covers engine-owned Vulkan memory and omits swapchain and driver allocations.

In play mode the collision page projects the first 128 live collider bounds. Gold identifies a support under either player. Edges crossing a clip plane may be omitted and the wireframes are an overlay. The asset page follows the selected model to its catalog source, GUID and local inputs. It also lists scene prefab placements. F8 refreshes the mesh library and catalog view.

```sh
make editor SCENE=assets/levels/02-prism.scene ARGS="--inspect frame"
make editor SCENE=assets/levels/02-prism.scene ARGS="--play --inspect physics"
```

An interrupted edit session is recoverable through its adjacent `.scene.recover` file. The editor verifies the disk scene fingerprint and journal checksum, then restores the retained command list and undo cursor. Keep both files when inspecting a recovery conflict.
