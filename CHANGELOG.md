# Changelog

## [1.0.6](https://github.com/inerthel-agi/no-flying-altitude-restrictions/releases/tag/v1.0.6) - 2026-12-30

### Fixed

- The plugin also works with launchers that start a copy of the game with sections added at its end. It used to stay off there and to say `this is not build 1.0.2.1 of the game` in `vise.log`.

## [1.0.5](https://github.com/inerthel-agi/no-flying-altitude-restrictions/releases/tag/v1.0.5) - 2026-12-27

First release, for GTA VI Xbox build 1.0.2.1. The versions before it were test builds.

### Added

- Planes and helicopters climb to 5000 m instead of 875 m.
- The air thins out near the new ceiling only. Without the plugin that starts at 800 m, and no lift is left at 2000 m.
- The red zone of the minimap and of the flight HUD moves up to the new ceiling.
- The game no longer removes an aircraft that the player took from the air traffic when it climbs above 2600 m.
- Missiles fired above 2700 m leave the aircraft. Without the plugin the game blows them up at the wing.
- Optional settings in `no-flying-altitude-restrictions.ini`: `Enabled` turns the plugin on or off, and `MaxAltitude` sets the ceiling from 875 to 5000 m.
- On another build of the game, or when another mod already hooks the same functions, the plugin stays off and gives the reason in `vise.log`.
