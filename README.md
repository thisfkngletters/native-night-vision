# Native Night Vision

Night vision for GTA VI story mode, as a [Kerosene](https://github.com/ACDevkit/Kerosene) addon. It uses the game's own night vision filter (`EquipmentNightVision`) and lets you adjust how it looks, how it sounds and how you turn it on.

| Off | On |
|---|---|
| ![Night vision off](docs/off.jpg) | ![Night vision on](docs/on.jpg) |

## Features

- **The game's own filter**, not an overlay drawn on top.
- **9 colour styles**: the original and 8 alternatives.
- **Picture controls**: strength, exposure, bloom, noise and noise size.
- **Goggles Only mode**: night vision only works while your character wears night vision goggles, and turns off when they come off.
- **On and off sounds**, with their own volume. You can replace them with yours.
- **Keyboard and controller**: hold a key or d-pad left. The hold time is adjustable.
- **Your settings are saved** between sessions.

## Screenshots

The same place with different settings:

| | |
|---|---|
| ![Olive tint](docs/style-olive.jpg) | ![Amber tint](docs/style-amber.jpg) |
| ![Brighter picture with grain](docs/bright-grain.jpg) | ![Brighter picture without visible grain](docs/bright-clean.jpg) |

## Requirements

- GTA VI running under [VODKA](https://github.com/skuza-oss/vodka)
- [Kerosene](https://github.com/ACDevkit/Kerosene) 0.13.5 or later, with the ViceHook it comes with

Tested on the Xbox Series build 1.0.2.1 with VODKA 0.9.0, Kerosene 0.14.5-alpha and ViceHook 0.29.2. Other versions and loaders are untested.

## Installation

1. Download `NativeNightVision-1.0.0.zip` from [Releases](https://github.com/thisfkngletters/native-night-vision/releases).
2. Extract it into VODKA's `mods` folder, next to `Kerosene.asi`:

   ```
   mods\
     Kerosene.asi
     NativeNightVision.asi
     NativeNightVision\
       on.wav
       off.wav
   ```

3. Start the game, or press **Insert** if it is already running.
4. Open Kerosene and go to **Addons > Native Night Vision**.

To uninstall it, delete `NativeNightVision.asi` and the `NativeNightVision` folder.

## Controls

| Input | Action |
|---|---|
| Hold **Ctrl+N** | Turn night vision on or off. You can change the key in Kerosene. |
| Hold **d-pad left** | The same on a controller, on foot only: in vehicles it is the radio. It is ignored while Kerosene's menu is open or another button is held. |

## Settings

| Setting | Default | Range | What it does |
|---|---|---|---|
| Style | Original | Original, Style 1–8 | Colour of the filter |
| Strength | 100% | 20–150% | Blend of the filter; 100% is the game's |
| Exposure | 0.0 | −2.0 to +2.0 | Makes the picture brighter or darker |
| Bloom | 100% | 0–300% | Glow around lights |
| Noise | 100% | 0–300% | Amount of grain |
| Noise Size | 75% | 25–300% | Size of the grain; 100% is the game's |
| Goggles Only | Off | On / Off | Requires night vision goggles |
| Sound Volume | 70% | 0–100% | Volume of the on and off sounds |
| Hold Time | 500 ms | 0–1500 ms | How long to hold the key or button; 0 is instant |
| D-pad Left (Controller) | On | On / Off | Enables the controller shortcut |

Goggles Only recognises Tactical Goggles 2 (men's and women's) and the goggles from the "Bird in the Hand" look.

To use your own sounds, replace `on.wav` and `off.wav` in the `NativeNightVision` folder. For MP3, delete the `.wav` files and add `on.mp3` and `off.mp3`.

## Technical details

- One `.asi` file, 64-bit, written in C++17, with no extra DLLs to install.
- Uses the Kerosene addon API and finds ViceHook's functions at runtime. If one it needs is missing, the addon's page says so.
- Applies the filter through ViceHook's time-cycle functions and adjusts it through the game's `postfx_*` variables.
- Does not modify game files or connect to the internet.

## Building

You need mingw-w64 (`x86_64-w64-mingw32-g++`):

```
./build.sh
```

The result is `build/NativeNightVision.asi`.

## License

[MIT](LICENSE). `third_party/kerosene` contains Kerosene's addon header, under its own [MIT license](third_party/kerosene/LICENSE).

This is an unofficial fan-made mod, not affiliated with Rockstar Games or Take-Two Interactive.
