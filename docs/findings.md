# What keeps aircraft down in GTA VI 1.0.2.1

Found by reading the code of `game_scarlett_master.exe` (SHA-256 `e95020b2…a08993`, COFF timestamp `0x6AF783D4`, image size
`0xB06D000`). Addresses are offsets from the image base. `tests/offline_test.cpp` runs the plugin on that code outside the game. Version 1.0.1
was flown in the game on 2026-12-27: the old ceiling was gone, but the climb died out at 1700 m and nothing held
the aircraft at 1900 m. That was the air density, which version 1.0.2 moves too. Version 1.0.2 was flown to 5000 m
the same day with an F-16 add-on. With version 1.0.4 its missiles blew up at the wing at 3000 m. With version 1.0.5, 36 missiles were
recorded in flight, up to 4080 m. Twelve of them were fired above 2700 m, and each of the 36 flew its full 5 seconds. The limits at
5400 m and above, and an aircraft taken from the air traffic, are only checked outside the game.

## The limits, from the ground up

| Height | Where | What the game does | What the plugin does |
|---|---|---|---|
| 700 m, gone at 875 m | `0x18F670`, reached only through `0x18F650` | Gives the four flight models (`0x2C8C70`, `0x2C9EF0`, `0x7FAB50`, `0x38E38B0`: planes and helicopters) the metres above the ceiling. Lift and thrust are multiplied by `1 - h / 175` (`0x3BF080`), rotor thrust by `10 / (10 + h)` (`0x38E6380`), and up to 2 g pushes a climbing aircraft down (`0x2C9190`). 700 m is for a player at the controls, 2450 m for anyone else, and 0 m inside a zone the map marks (`0x1FFB5C0`). | Same formula with a ceiling of `MaxAltitude - 175`, for everyone and everywhere, marked zones included |
| the same | `0xB84C90` | The same ceiling for the minimap (`0xB84B33`), the flight HUD (`0x22CD13B`) and a script native (`0x4A84AB0`). The red zone and event `0x222368D4` (`0x45502C0`, alarm only, no force) follow from it. | Returns the same ceiling |
| 800 m, gone at 2000 m | `0x523ED70`, table at `0x651C2A0` | Air density: 1 up to 800 m, then a straight line down to 0 at 2000 m. Lift (`0x3B96A0`), drag (`0x3B8510`, `0x3B92C0`, `0x3BE340`), propellers and rotors (`0x523ECB0`) are multiplied by it, jet thrust by its square root (`0x3BDCC0`): 8 % of the lift and 29 % of the thrust are left at 1900 m. | The same curve, moved up as far as the ceiling |
| 2600 m | `0x4D50B0` | Deletes vehicles of population type `0x1F` (air traffic). Nothing found resets that type when a player takes one. | Skipped while the player's vehicle is above 2500 m |
| 2700 m | `0x3B01520`, through `0x29822F0` | Blows up a missile, or any other projectile, whose next position is outside the box of the world (`0xA9D6080`, made by `0x23C2D20`) or of the map's collision (`0x9E71460`). One still under the wing is removed. | Answers for the same spot at 700 m |
| 5400 m | `0x374E20` queues `0x274FF80` | Ends the physics of a moving body: the aircraft would hang in the air. Also below -3400 m. | Skipped between 0 and 100000 m |
| 10800 m | `0x4A248B0`, box made by `0x52DBAB0` | Rejects a camera outside the box of the world: the view would freeze. | Raises the top of the box to 100000 m |

Above that nothing was found up to 100 km: the physics broadphase is a tree of float boxes without world bounds (`0x1DB3190`,
`0x4ED9AC0`), and a position keeps Z as a plain float (only X and Y are packed on a 32 m grid). `MaxAltitude` stops at 5000 m by
choice: higher up feels like space. The limits above it are still lifted, as an aircraft with speed coasts past the ceiling.

In the 847 functions the flight models reach, the height is used for three things: the ceiling, the air density and the turbulence.

## Looked at and left alone

- Turbulence (`0x2CCC00`, `0xF55980`): stronger in clouds and wind, but its table (`0x6514600`) gets weaker with height. The wind
  stops growing at a height the weather sets, 500 m on the day it was read (`0x4FE47E0`).
- The floats 700 (`0x6162460`) and 2450 (`0x616840C`) in `.rdata`: other code reads them too.
- `[0x74FC260] + 0x452` (bit 1) and `+ 0x45C`: a ceiling for the HUD only, set by scripts (`0x22DE0E0`, cleared by `0x22DE100`).
  The physics never reads it. A mission that sets it still shows its own red zone.
- Other uses of the world's limits at 2700 m (`0x615DD3C`, `0xA9D6080`): places for script spawns, AI targets, streaming boxes, the end of
  a shot (`0x103BC40`, which makes it shorter in the same direction), and a camera that stops at 2690 m (`0x322BD60`; it looks like the
  free camera, which is not proven). None of them moves or removes the player's vehicle.
- Missiles that leave 40 degrees to the right of the nose, as those of the F-16 add-on did at every height. A missile goes where the
  camera looks, but at most 50 degrees to the side of its launcher and 65 degrees above or below it (`0x1790350`). A launcher points along
  the X axis of its bone. In that model the X axis of `weapon_2a` and `weapon_2b` pointed to the right of the plane, not forward: the
  model has to turn those bones.
- `0x374E20` queues one callback a frame for each moving body above 5400 m, as the plugin lets them move on. The one queue whose
  size is known holds 512 (`0x26695C0`), far more than an aircraft and its debris.

## Structures

| What | Where |
|---|---|
| Vehicle | `+0x30` entity type (2), `+0x70` packed position (Z at `+0x78`), `+0x9C` entity index, `+0xFA` 1 plane, 5 helicopter |
| Physics level | `*(0xABBF348)`, slots at `*(level + 0x28)`, 16 bytes each: body, then its generation (u16 at `+8`) |
| Physics body | packed position at `+0x80` (Z at `+0x88`), handle at `+0x10`: slot in the low 16 bits, generation above |
| Player's vehicle | `*(0xAB760C8)`, null on foot |

## What launchers change in the code

A launcher may start a copy of the game with sections added at its end. The copies that were looked at have an image size of `0xB073000`,
the same timestamp, and not one byte of difference in the code. So the plugin takes a larger image, and the functions still have to be where
they were. Up to version 1.0.5 it asked for the exact size and stayed off.
Version 1.0.6 was flown with one of those launchers on 2026-12-30.

A launcher may load the game as a DLL. The game's thread variables are then no longer the first in the list, so it puts a call to a
stub and a nop in place of each `mov r, gs:[58h]` (9 bytes, 53246 of them), and may change the other reads that go with it. Of the seven
functions only `make_world_box` has any, from `+0x04` to `+0x22`, and its pattern leaves those bytes open. The hook does not mind: VISE
moves the first 10 bytes and returns right behind them.

The offline test runs on the code as it is in the game's file, with a larger image size, with those calls, and with the read of `_tls_index`
taken out as well. Version 1.0.3 differs from the one that was flown only in this pattern.

## Why VISE's hooks and not ViceHook's

In the `ViceHook.dll` that came with VISE 1.0.1, `hookInstall` is a stub: it writes null to `*original` and returns 0, and
`hookRemove` returns 0, so hooks made that way silently do nothing. The one that came with VISE 1.1.0 has a real body, which was not
looked into. `register_hook` of the VISE host (ABI 1.6 and later) works in both, and VISE takes its hooks out by itself on shutdown
or after a fault.

## Moving to another build

The plugin stays off on any other build and says so in `vise.log`. To move it: change the build constants in `src/plugin.cpp`, run
`tests/offline_test.cpp` on the new exe, take the new addresses from the patterns the log reports, then check the structures above again.
