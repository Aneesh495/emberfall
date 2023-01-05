# Playing The Lantern Reach

Unpack the archive and run `./play` from the extracted directory. The game stores its checkpoint and settings in the per-user SDL preferences directory. Pass `--profile DIRECTORY` to choose an isolated profile. The macOS preview bundles MoltenVK and the Vulkan loader. On Linux, install a Vulkan 1.3 GPU driver and loader before launching.

| Action | Keyboard | Gamepad |
| --- | --- | --- |
| Walk | WASD | Left stick |
| Jump | Space | A / south |
| Use lantern or push crate | E | B / east |
| Switch explorers in solo | Tab | Y / north |
| Toggle companion follow in solo | F | Left shoulder |
| Crouch | Left Ctrl | Right shoulder |
| Pause | Escape | Start |
| Navigate menus | Arrows, Enter | D-pad, A / south |
| Fullscreen | F11 | Settings menu |

The idle explorer stays where you leave them until you toggle Follow. The Aperture needs an explorer on each of the two plates. One explorer holds the Prism interlock while the other rotates the lantern. In the Meridian, board the ferry before powering it from shore. Beacons save both explorers at a safe position on the current level.

## Local network play

Run `./play --host 48732 --key SHARED_KEY` on the host. Run `./play --join HOST_IPV4 48732 --key SHARED_KEY` on the other machine. Use the same content package on both machines. The host controls level changes and owns the save. The key identifies the session on a trusted network.

In co-op, F9 opens the traffic panel. The traces show sends and receives per second in 250 ms samples over the last 12 seconds. The host shows the latest applied remote input sequence. The client shows pending prediction commands and correction distance after replaying unacknowledged inputs. Pass `--network-monitor` to open the panel at launch.


## Campaign controls

The chapter selector lists maps through the highest unlock recorded in the profile. To reset a room, press R or choose Restart checkpoint. The two explorers must stand in a shared beacon's glow to save new rooms. Loading that beacon restores the recorded landing and its completed entry circuit. The rest of the room resets to its authored state. The three opening maps retain their original beacons and exit rules.

Press H or the gamepad View/Back button for the current room hint. Use Solo timing assist in Settings to keep a triggered timer open. It applies when the room is next loaded or restarted. It leaves the relay and optics conditions intact. In solo, Tab switches the active explorer. F enables or stops following. Follow is optional and leaving the companion parked is part of some solutions.

Keyboard bindings can be set in `controls.txt` in the profile directory. Use one action and a key name per line. Quote a key name that contains spaces. Restart the game after editing. Supported actions are `forward`, `back`, `left`, `right`, `jump`, `use`, `crouch`, `switch`, `follow`, `restart` and `hint`. Each action needs a distinct key. The menu arrows, Escape, Enter, F9 and F11 are reserved.

```text
forward I
left J
back K
right L
use "Right Shift"
```

Use `--profile DIR` to choose a known profile directory. A typical macOS installation uses the per-user Emberfall preference folder. For LAN play both machines need the same release and shared key. The host owns checkpoint writes. On a reconnect, the joining player receives the host's current map and authoritative state.
