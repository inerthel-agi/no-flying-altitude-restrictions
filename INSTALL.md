# Install No Flying Altitude Restrictions

## Requirements

- GTA VI story mode, Xbox build `1.0.2.1`.
- A launcher that loads [VISE](https://github.com/letilav0/VISE) with plugin interface `1.6` or later.

## Install the `.asi` file

1. Close the game.
2. Download `no-flying-altitude-restrictions.asi` from the Assets section of the [latest release](https://github.com/inerthel-agi/no-flying-altitude-restrictions/releases/latest).
3. Find the `plugins` folder used by VISE, next to `vise.ini`. Copy `no-flying-altitude-restrictions.asi` directly into that folder.
4. Start the game with the launcher that loads VISE.

## Verify the installation

Open `vise.log` next to `vise.ini`. With the default settings, look for this line:

```text
[no-flying-altitude-restrictions] on: planes and helicopters climb to 5000 m
```

If the plugin reports `off:`, read the reason on that line. If the plugin is absent from the log, check that the `.asi` is in the `plugins` folder used by the launcher you started.

## Uninstall

Close the game and remove `no-flying-altitude-restrictions.asi` from the `plugins` folder.
