# Save Anywhere

A mod for [Zelda 64: Recompiled](https://github.com/Zelda64Recomp/Zelda64Recomp) (Majora's Mask) that lets you **save at any moment** and **load back at the same spot**.

> **Made with AI:** this mod's code, build setup and README were written with the help of an AI coding assistant (Claude by Anthropic).

## How to use

Hold **L + R** together during gameplay. You'll hear a confirm sound and see the owl save icon in the bottom-right corner.

With the default controls that's:

| Keyboard | Xbox controller | PlayStation controller |
|---|---|---|
| **E + R** | **LB + RT** | **L1 + R2** |

To load, pick your file on the file select screen as usual. You're put back in the same area, at the same spot, facing the same way.

The combo can be changed in the mod's settings (Mods menu): **L + R**, **L + D-Pad Down**, **L + Z** or **R + D-Pad Up**.

## What's saved

- Everything the game normally saves: items, masks, songs, flags, rupees, health, the day and time.
- Your exact position: scene, room, spot and the direction Link faces.

## Things to know

- **What resets:** enemies, pots and other temporary things in the room go back to how they are when you walk in.
- **In the air, swimming, on a moving platform or on Epona:** you load at the last spot where you stood on solid ground.
- **In a grotto:** you load just outside it.
- **Can't save while:** the pause menu is open, a scene transition is happening, the Game Over screen is showing, or a cutscene is playing. You'll hear an error sound.
- **One slot:** it uses the same slot as the game's autosave and owl statues, so each save replaces the last one. The game's own autosaves also keep your exact spot while this mod is on.
- **If autosave is turned off** in the game's settings, the save is deleted once you load it, like original owl saves.
- **L also toggles the minimap**, so combos with L may flip it. If you use [Quick Bottles](https://thunderstore.io/c/zelda-64-recompiled/p/LT_Schmiddy/Quick_Bottles/) (which also uses L), pick **R + D-Pad Up**.

## Install

1. Download `mm_recomp_save_anywhere.nrm` from the [Releases](../../releases) page.
2. Drag it onto the game window, or copy it into the mods folder:
   - Windows: `%LOCALAPPDATA%\Zelda64Recompiled\mods`
   - Linux: `~/.config/Zelda64Recompiled/mods`
   - macOS: `~/Library/Application Support/Zelda64Recompiled/mods`
3. Open **Mods** in the game and make sure **Save Anywhere** is on.

Requires Zelda 64: Recompiled **1.2.2** or newer.

## How it works

- The save is made with the game's own autosave function, so all normal save data is written the standard way into the owl/autosave slot.
- The owl save area in flash is 0x4000 bytes, but the game only uses the first 0x3CA0. The mod stores Link's position (with a checksum, plus the save's day and time to match it to the right save) in that unused space at offset 0x3F00.
- On load, the position goes into the game's own respawn data, the same system used when you fall into a pit, so the right room is loaded and Link appears at the saved spot.

## Building

You need `clang` and `ld.lld` with MIPS support (LLVM 18.1.8 works; 19.1.0 is known to have MIPS problems), `make`, and `RecompModTool` from the [N64Recomp releases](https://github.com/N64Recomp/N64Recomp/releases).

```bash
git clone --recurse-submodules https://github.com/kftn-1911/SaveAnywhereMod
cd SaveAnywhereMod
make
RecompModTool mod.toml build
```

The mod is written to `build/mm_recomp_save_anywhere.nrm`. Source: [src/save_anywhere.c](src/save_anywhere.c).

Based on [MMRecompModTemplate](https://github.com/Zelda64Recomp/MMRecompModTemplate). No game assets are included.

## License

[CC0 1.0](LICENSE) (public domain), same as the template.
