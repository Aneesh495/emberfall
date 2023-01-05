# Campaign runtime and verification

The campaign uses the existing SDL/Vulkan game, fixed-tick world, scene workshop, transport and package. The playable content and dependency lineage live under [assets/levels](../assets/levels). The [level bible](CAMPAIGN.md) links each map to an input route and explains intended play and recovery.

![Campaign runtime](diagrams/campaign.svg)

## Scene rules

- A pressure plate can belong to Ember, Gleam or cargo. Deck-mounted plates also require contact with the addressed moving platform.
- A lever toggles on interaction. Its parameter specifies the allowed explorer, and destination X declares whether it starts energized. Lamps show energized devices.
- A receiver lights when a lantern heading matches and the current collision scene leaves the beam unobstructed. A shutter is a physical door on the same collision path.
- All, any, latch, timer and inverter nodes evaluate by ascending stable node ID. Inputs must refer to earlier signal nodes. Latches have an optional reset input. A timer holds its output after power drops. Solo timing assist retains that output until map reset.
- The linked exits of new maps need a live circuit and both explorers. The original exits keep their historical rule so existing tapes replay from the same inputs.
- A new checkpoint names the latches restored on reload. Entry resets restore initial device positions, lantern directions and lever state. Checkpoint restoration resets transient motion and reapplies only the named latch state.

## Implementation walkthroughs

1. [Counterbalance](../assets/levels/04-counterbalance.scene) combines a movable crate, cargo-only plate and Gleam's interlock. The physical iris opens when the latch records both signals. Crossing together saves the landing. Restart and verify the crate returns to its original track.
2. [Glassworks](../assets/levels/07-glassworks.scene) puts moving geometry in a beam corridor. [Game simulation](../src/game.cpp) checks shutters using the same collision representation as the explorers.
3. [Lockkeeper](../assets/levels/06-lockkeeper.scene) starts a lift only after both body support IDs match it. The existing controller consumes platform displacement when carrying a rider.
4. [The finale](../assets/levels/36-lantern-reach.scene) chains five room circuits. The [loopback diagnostic](../tests/campaign_routes.cpp) keeps the authoritative session running through the full campaign, reconnects twice and reloads a host checkpoint.

## Run and reproduce

```sh
make test
make campaign-playthrough
make campaign-net
make campaign-verify
make campaign-controls
make campaign-package
```

Use a fresh directory for the packaged profile. The replay workload submits both controller inputs to the normal level simulation and advances only from the regular completion predicate. It records the stage's start viewport, final credits, renderer timing, simulation frame time, allocated Vulkan resources and process high-water RSS.

```sh
dist/unpacked/The-Lantern-Reach/play \
  --profile work/fresh-profile --campaign-replay build/campaign-evidence/traces \
  --replay-fast --screenshots build/campaign-evidence/views \
  --metrics build/campaign-evidence/performance.csv
```

Fast playback processes up to sixteen game ticks per rendered frame. Use its timing only for comparisons under the declared replay profile. Run `--campaign-cycles 2` to exercise a finite repeated-transition workload. The per-map load time includes scene lookup, asset preparation and world activation. The GPU and RSS counters describe the observed machine and configuration in the evidence.

To check an evidence bundle, check out its source SHA, build and cook it, then point `make campaign-verify CAMPAIGN_RUN=/path/to/campaign-evidence` at the extracted directory. Runtime tapes replay exactly within their recorded simulation and cooked geometry. Build them on the target architecture. The independent checker reads stored tapes without consulting the route planner. It rejects scene substitution, recorded state divergence, incomplete exits and removal of an explorer's input even when ordinary file hashes are regenerated.

Use the first route failure's map ID and stage number to locate its source. The local cooker leaves the previous manifest in place when source validation fails. If the game reports a scene change during play, recook and restart with the original profile intact.
