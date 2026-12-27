# No Flying Altitude Restrictions

No Flying Altitude Restrictions is a VISE plugin for GTA VI story mode on Xbox build 1.0.2.1. It raises the flight ceiling of planes and helicopters, 875 m in the game, to a height you set. The flight model, the minimap and the flight HUD all follow the new ceiling.

[docs/findings.md](docs/findings.md) lists each limit, where it sits in the game's code and what the plugin does about it.

## Requirements

- GTA VI Xbox build 1.0.2.1, with any launcher that loads VISE
- [VISE](https://github.com/letilav0/VISE) with plugin interface 1.6 or later. The plugin was flown with VISE 1.1.0.
- To build: Visual Studio 2022 Build Tools in their default folder, with the C++ x64 tools and a Windows SDK

## Install

Build the plugin. There is no ready-made file yet.

```powershell
.\build.cmd "C:\Games\GTA VI\game_scarlett_master.exe"
```

The path is optional. With it, `build.cmd` also tests the plugin on the code in that file. The game does not start, and its files stay as they are.

Close the game and copy the plugin and its settings into VISE's `plugins` folder:

```powershell
Copy-Item build\no-flying-altitude-restrictions.asi, no-flying-altitude-restrictions.ini "C:\Games\GTA VI\plugins"
```

Start the game. `vise.log`, beside `vise.ini`, then has this line:

```text
[no-flying-altitude-restrictions] on: planes and helicopters climb to 5000 m
```

A line that starts with `off:` gives the reason why the plugin does nothing.

To remove the plugin, close the game and delete both files.

## Usage

Fly a plane or a helicopter. The plugin has no key and no menu.

Lift and thrust fade out over the last 175 m below `MaxAltitude`, as they do below the game's own limit.

## Configuration

`no-flying-altitude-restrictions.ini` has one section, `[altitude]`. The plugin reads it once, when the game starts.

| Name | Type | Default | Effect |
| --- | --- | --- | --- |
| `Enabled` | `0` or `1` | `1` | `0` leaves the game's own limits in place. |
| `MaxAltitude` | number, in metres | `5000.0` in the file, `20000` if the line or the file is missing | The highest an aircraft can climb, from `875` to `20000`. A value outside that range is brought back into it. |

## Limitations

- The plugin works with build 1.0.2.1 only. On any other build it stays off and says so in `vise.log`.
- It was flown in the game up to 5000 m, in a plane and with one launcher. Helicopters, an aircraft taken from the air traffic, heights above 5000 m and the changes that other launchers make to the game's code are only covered by the offline test.
- The ceiling is the same for every aircraft, those flown by the game's characters included. It also replaces the ceiling of any zone that the map gives one of its own.
- A mission that sets its own ceiling on the HUD still shows it.
- An aircraft with enough speed coasts past `MaxAltitude` before it comes back down.
- If another mod has changed one of the six functions that the plugin hooks, the plugin stays off.

## License

MIT, see [LICENSE](LICENSE). `vise/vise.h` is part of VISE, also under the MIT License, see [vise/LICENSE](vise/LICENSE).

This project is not affiliated with Rockstar Games or Take-Two Interactive. It contains no files of the game.
