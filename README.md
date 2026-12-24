# Collect Money for GTA San Andreas

Press **F7** for a mouse menu that collects the money from **every property you own across the whole map**, all at once. It doesn't matter where you are or how far away the properties are.

## Requirements

- GTA San Andreas for PC, **version 1.0 US**. On other versions the mod shows a message and switches itself off.
- An ASI loader.

## Install

1. Download the zip from the [latest release](https://github.com/FeverDreams420/gta-sa-collect-money/releases/latest) and extract it.
2. Drag the two files from the folder inside into the folder that contains `gta_sa.exe`.
3. Start the game, load a save and press F7.

Make a separate save before trying it. To uninstall, delete the two files.

## Use

- Click **Collect all property money** to get paid.
- Close the menu with **Close**, F7 or Esc.
- CJ's controls are frozen while the menu is open, but the game is not paused.
- The menu does not open during cutscenes, replays or the pause menu.

To use another key, change `FKey` in `CollectMoney.ini` to a number from 1 to 12 and restart the game.

## How it works

The mod goes through every property you own on the map and pays you everything each one owes, up to the game's normal limit for that property. You never have to visit them. Only property income is collected, not cash dropped on the street.

## Build

You need a 32-bit MinGW compiler (`i686-w64-mingw32-g++`) on your PATH. Then run this in PowerShell:

```powershell
./build.ps1
```

The source is in `src/CollectMoney.c`.

---

Unofficial fan mod, not affiliated with Rockstar Games or Take-Two Interactive. No game files are included.
