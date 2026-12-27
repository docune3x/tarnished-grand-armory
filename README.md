# Tarnished Grand Armory

An offline, single-player cheat menu for Elden Ring on PC. It sits on top of the game as its own window.

![The map, with every Site of Grace](docs/map.png)

*Picture taken with test data. In your game, every pin sits where the game says it is.*

> **Offline only.** It won't attach while Easy Anti-Cheat is running. Never take a cheated save online, because you can be banned.

## What it does

- **Player and combat:** god mode, infinite stamina, FP, items and arrows, heal, one-hit kills, invisible to enemies, freeze enemies, kill nearby enemies, 100% drop rate
- **Items:** about 2,500 items, with upgrade levels and affinities, plus ready-made packs
- **Builds:** nine complete builds. One click sets your stats and gives you the gear to equip
- **Map:** 418 places on a map you can drag, zoom and search. Double-click a grace to go there
- **Bosses:** 207 bosses. See who's beaten, fight one again, or mark one as beaten
- **Boss rush:** back-to-back bosses with a timer and healing in between. Use a ready-made run or your own list
- **World:** unlock graces, maps, cookbooks, whetblades, summoning pools and colosseums. Change the time of day and the weather
- **Menus:** open level up, shops, smithing and storage from anywhere
- **Stats and movement:** runes, keep your runes when you die, stats, speed, no gravity, walk through walls, teleport
- **Saves:** keep named copies of your save and swap between them
- **Favorites and hotkeys:** pin what you use most, and pick your own keys or controller buttons

| Builds | Boss rush |
| --- | --- |
| ![Builds](docs/builds.png) | ![Boss rush](docs/rush.png) |

## Getting started

You need Windows, the Steam version of Elden Ring, and game version **1.12 to 1.17.2**.

1. Download the zip from the Releases page and extract it.
2. Open Steam, then run `TarnishedGrandArmory.exe`.
3. Go to **Setup > Launch offline**. This backs up your save first.
4. In the game, set network to offline and graphics to **Borderless Windowed**.
5. Load your character. **Insert** shows or hides the menu.

## Hotkeys

These are the defaults. Change them in **Setup**, where Xbox-style controller buttons work too. They beep while the menu is hidden: high is on, low is off.

| Key | Action | Key | Action |
| --- | --- | --- | --- |
| F1 | God mode | F7 | Save spot |
| F2 | Infinite stamina | F8 | Teleport back |
| F3 | Infinite FP | F9 | Kill nearby enemies |
| F4 | One-hit kills | F10 | Heal |
| F5 | Speed | F11 | Walk through walls |
| F6 | Freeze enemies | Page Up / Down | Fly up / down |

## Good to know

- **Some changes are permanent:** items, builds, runes, stats, unlocks, boss changes and New Game+ level are saved to your character. Toggles and the weather only last while they're on.
- **Backups:** your save is backed up before the first permanent change in each session, in `%AppData%\EldenRing_Backups`. To restore one, close the game and load it from the **Saves** page. The save file holds all your characters, so restoring affects all of them.
- **Story bosses** may not come back cleanly with "Fight again".
- **Walk through walls:** land close above solid ground. If there's nothing below you, or a long drop, it puts you back where you took off. That only works within 250 metres, so further out make sure you can see the ground first. Falling out of the world kills you even in god mode.
- **The map** is drawn by this tool from the positions in your own game, so it only appears once your character is loaded. It uses none of the game's artwork.
- **Boss rush:** beaten bosses come back for the run, and what you beat stays beaten.
- **DLC:** only turn on DLC options for DLC you own.
- **New game patches** need an update here. On a version it doesn't know, the tool refuses to attach.
- **Antivirus:** Windows Security has flagged this program. It isn't signed, and it edits another program's memory, which is also what some malware does. Don't turn your antivirus off for it. Every release is built from this source by GitHub Actions and comes with a checksum. If you're not comfortable with it, build it yourself or skip it.

## What's been tested

Tested in the real game on 1.17.2 only. Other listed versions use known addresses but haven't been played on. These haven't been tested in the real game yet: rune multiplier, auto heal, Rune Arc effect, infinite FP, items and arrows, New Game+ level, summoning pools, colosseums, and DLC options.

## Build it

On Linux or WSL with mingw-w64:

```sh
sudo apt install g++-mingw-w64-x86-64
./build.sh
```

## Licence

[AGPL-3.0](LICENSE). If you share a changed version, you have to share its source too. See [CREDITS.md](CREDITS.md) for the projects this is built on.

Made with help from Claude. Not affiliated with FromSoftware or Bandai Namco. Elden Ring is their trademark. Use at your own risk.
