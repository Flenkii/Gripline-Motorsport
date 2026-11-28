# Gripline Motorsport

**Your wheel. 1:1.** · *Dein Lenkrad. 1:1.*

A cockpit mod for **Forza Motorsport 5 on PC** (Azimuth): the in-game steering wheel turns **1:1 with your real wheel** (900° or whatever you set), the driver's **hands can be hidden**, you can **drive with the keyboard**, and a **live telemetry panel** shows what your car is really doing. Everything is set in an **F8 menu** right in the game.
The Forza Motorsport 5 sibling of [Gripline](https://github.com/Flenkii/Gripline) for Forza Horizon 2. One plugin for [Extra Options](https://github.com/RokkuDayo/ForzaHorizon2_ExtraOptions). Texts in English and German.

**[⬇ Download the latest version](../../releases/latest)** · **[💬 Discord](https://discord.gg/g83eBcrq)** (help, ideas, new versions) · current version: **0.6.0**

> Gripline Motorsport is new and in active development. The release list shows what is new.

![The F8 menu in five of the ten colours, the live telemetry panel and the in-game cards](docs/screenshots/gripline-motorsport-overview.png)

<sub>Pictures drawn by the mod's own menu and card code with `tools/preview.py`. More in [docs/screenshots](docs/screenshots).</sub>

---

## Features

- **Steering wheel 1:1**: the cockpit wheel turns exactly as far as your real wheel (900° or whatever you set in the Azimuth launcher), for every car.
- **Hide hands**: removes the driver's hands and arms in cockpit view.
- **Keyboard driving**: drive with WASD. The game sees a normal controller, so menus work with the keyboard too.
- **Live telemetry**: speed, grip and slip angle, side force, accelerating and braking, turn rate, slope, 0-100 km/h (0-60 mph), 0-200 km/h, quarter mile, braking distance and best values. The position, opacity and size can be changed.
- **In-game cards and F8 menu**: all settings change right in the game. Ten colours, including black and rainbow.
- **English and German**: English by default. Switch to German in the F8 menu.

## Requirements

- Forza Motorsport 5 (Xbox One, version 1.0.0.20) running in Azimuth 1.0.4 or newer.
- Extra Options 0.6.1 or newer (the `winmm.dll` in your Azimuth folder), which loads Forza Motorsport 5 plugins.
- A Windows PC.

## Installation

1. Download `Gripline-Motorsport-0.6.0.zip` from [Releases](../../releases).
2. Copy the `Gripline Motorsport` folder into `<Azimuth folder>\mods\Forza Motorsport 5\`.
3. Start Forza Motorsport 5 from Azimuth.
4. At the very first start Gripline makes the cockpit files for all cars. A card asks you to restart the game once; after that the wheel turns 1:1.

To remove it, delete the `Gripline Motorsport` folder.

## Controls

| Key | Action |
| --- | --- |
| F8 | Open or close the Gripline menu |
| Up / Down | Choose a row |
| Left / Right / Enter | Change the value |
| Esc / Backspace | Back or close |

Telemetry: F8 > Live telemetry > Telemetry panel. The car is found the first time you drive in cockpit view; after that the panel works in every camera.

### Keyboard driving

| Key | Action | Key | Action |
| --- | --- | --- | --- |
| W | Throttle | S | Brake |
| A / D | Steer | Space | Handbrake |
| E / Q | Shift up / down | Left Shift | Clutch |
| R | Rewind | C | Look back |
| Num 4 / Num 6 | Look left / right | Tab | Camera |
| T | FM5 telemetry | Esc | Pause |
| Enter / Backspace | Confirm / back | X / Y | X / Y button |
| Page Up / Page Down | Tab left / right | Arrow keys | Menu navigation |

Every key can be changed in `Gripline_Motorsport.ini` under `[Keys]`, for example `Throttle=W,Up`.

## Settings file

`Gripline_Motorsport.ini` is created in the plugin folder at the first start. Everything in it can also be changed in the F8 menu.

| Section | Keys |
| --- | --- |
| `[Cockpit]` | `SteeringAnimation`, `HideHands` (take effect after a restart) |
| `[Display]` | `Cards`, `Accent` (colour), `German` |
| `[Keyboard]` | `Enabled`, `SteerTime`, `ReturnTime`, `PedalTime` |
| `[Keys]` | one line per action |
| `[Telemetry]` | `Panel`, `Show`, `Position`, `Opacity`, `Size`, `Imperial` |

The log `Gripline_Motorsport.log` in the same folder says what Gripline did at the last start. Please attach it to bug reports.

## Known limits

- Offline only, like Forza Motorsport 5 on Azimuth itself.
- The telemetry needs a short moment in cockpit view each race to find your car.
- A few cars keep the game's normal wheel animation because their files cannot be read yet. The log names them.

## Building

Gripline Motorsport is plain C. Build it with [zig](https://ziglang.org) 0.15 or newer:

```sh
sh build.sh path/to/zig
```

This writes `GriplineMotorsport.dll`. `tools/preview.py` draws the cards, menu and telemetry panel into a PNG for checking the look without the game.

## Versions

Versions follow `MAJOR.MINOR.PATCH`: new features raise the middle number (0.7.0), fixes the last one (0.6.1). 1.0.0 comes with freecam and getting out of the car. See [CHANGELOG.md](CHANGELOG.md).

## License

GPL-3.0, see [LICENSE](LICENSE). The animation curve tables follow the format documented by LSLib (MIT).

## Credits

- Azimuth by Almost There Games.
- Extra Options by RokkuDayo, which loads this plugin.
- Made by Flenkii.
