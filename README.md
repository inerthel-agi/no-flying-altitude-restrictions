# No Flying Altitude Restrictions

![A fighter jet breaks through a red altitude line above a coastal city](banner.png)

No Flying Altitude Restrictions is a VISE plugin for GTA VI story mode on Xbox build 1.0.2.1. It raises the flight ceiling of planes and helicopters from 875 m to 5000 m, or to a lower height you set. The flight model, the minimap and the flight HUD all follow the new ceiling.

[docs/findings.md](docs/findings.md) lists each limit, where it sits in the game's code and what the plugin does about it. [CHANGELOG.md](CHANGELOG.md) lists the versions.

## Requirements

- GTA VI Xbox build 1.0.2.1, with any launcher that loads VISE
- [VISE](https://github.com/letilav0/VISE) with plugin interface 1.6 or later. The plugin was flown with VISE 1.1.0.

## Install

See the [installation guide](INSTALL.md) for step-by-step instructions and troubleshooting.

Close the game, copy `no-flying-altitude-restrictions.asi` from the [latest release](https://github.com/inerthel-agi/no-flying-altitude-restrictions/releases/latest) into VISE's `plugins` folder, and start the game again. `vise.log`, beside `vise.ini`, then has this line:

```text
[no-flying-altitude-restrictions] on: planes and helicopters climb to 5000 m
```

A line that starts with `off:` gives the reason why the plugin does nothing.

To remove the plugin, close the game and delete the file.

To build the plugin, run these lines in the x64 Native Tools Command Prompt of Visual Studio 2022 (C++):

```bat
mkdir build
cl /nologo /std:c++20 /O2 /MT /EHsc /utf-8 /arch:AVX /Ivise /Fobuild\ /LD src\plugin.cpp /Febuild\no-flying-altitude-restrictions.asi
```

## Usage

Fly a plane or a helicopter. The plugin has no key and no menu.

Lift and thrust fade out over the last 175 m below `MaxAltitude`, as they do below the game's own limit.

## Configuration

The settings are optional. To change one, copy [no-flying-altitude-restrictions.ini](no-flying-altitude-restrictions.ini) from this repository into the `plugins` folder, beside the plugin. It has one section, `[altitude]`. The plugin reads it once, when the game starts, and uses the defaults without it.

| Name | Type | Default | Effect |
| --- | --- | --- | --- |
| `Enabled` | `0` or `1` | `1` | `0` leaves the game's own limits in place. |
| `MaxAltitude` | number, in metres | `5000.0` | The highest an aircraft can climb, from `875` to `5000`. A value outside that range is brought back into it. |

## Limitations

- The plugin works with build 1.0.2.1 only. On any other build it stays off and says so in `vise.log`.
- It was flown in the game in a plane, up to 5000 m with one launcher and also with a second one that starts its own copy of the game. Helicopters, an aircraft taken from the air traffic and the changes that other launchers make to the game's code are only covered by the offline test.
- The ceiling is the same for every aircraft, those flown by the game's characters included. It also replaces the ceiling of any zone that the map gives one of its own.
- A mission that sets its own ceiling on the HUD still shows it.
- An aircraft with enough speed coasts past `MaxAltitude` before it comes back down.
- If another mod has changed one of the seven functions that the plugin hooks, the plugin stays off.

## License

MIT, see [LICENSE](LICENSE). `vise/vise.h` is part of VISE, also under the MIT License, see [vise/LICENSE](vise/LICENSE).

This project is not affiliated with Rockstar Games or Take-Two Interactive. It contains no files of the game.
