# Islets Aspect Ratio Fix

![Islets at 3440x1440 with the fix](images/screenshot.png)

An aspect ratio fix for **Islets**: native support for ultrawide (21:9) and
taller screens (16:10, Steam Deck).

## What it does

- **More of the world, never stretched.** Wider screens see more to the sides (Hor+);
  16:10 and Steam Deck see more above and below (Vert+). 
- **Room edges stay hidden.** Where a room is smaller than your screen, black bars
  cover what's past its edge, so you never see unfinished space.
- **The HUD moves to your screen's edges and corners.** Health goes top-left, shells
  and pause stats top-right, and area names to the bottom. The interface keeps its
  proportions, and on very wide screens it stops at 21:9 so it stays in view.
- **Menus are untouched.** The title screen and menus stay at 16:9 with black bars,
  as designed.
- **Nothing is changed on disk.** The fix makes no changes to the game files or your
  saves. Delete the two files to remove it.

## Install

1. Pick the build for your store:
   - **Steam:** the `steam-x86` folder.
   - **GOG and Epic:** the `gog-epic-x64` folder.
2. Copy `version.dll` and `IsletsUltrawideFix.ini` into the game folder, next to
   `Islets.exe`.
3. Start the game. It uses your desktop resolution.

To uninstall, delete `version.dll` and `IsletsUltrawideFix.ini`.

### Steam Deck and Linux (Proton)

Add this to the game's launch options in Steam:

```
WINEDLLOVERRIDES="version=n,b" %command%
```

## Settings

Everything is in `IsletsUltrawideFix.ini`, and each option is described there. Most
changes apply live, so edit, save and look. A few useful ones:

| Option | What it does |
|---|---|
| `Enabled` | `0` runs the game as if the fix weren't installed. |
| `Width`, `Height` | Play at a resolution other than your desktop's, e.g. `1280` and `800`. |
| `HudEdges` | `0` keeps the HUD in the centred 16:9 area. |
| `HudMaxAspect` | The widest shape the HUD spreads to (default `2.4`, 21:9). `0` means no limit. |

## Supported builds

| Store | Build | Folder |
|---|---|---|
| Steam | 32-bit | `steam-x86` |
| GOG | 64-bit | `gog-epic-x64` |
| Epic | 64-bit (same files as GOG) | `gog-epic-x64` |

The fix finds what it needs by name when the game starts, so small game updates
should keep working. If it can't find something, it leaves that part of the game
alone and notes it in the log.

## Known issues

- **Map screen:** the map's dark backdrop only covers the 16:9 middle. You can see a
  bit more of the map past it, which is harmless.
- **16:10 and 32:9 are less tested:** 16:10 has been tested a little bit but 32:9 is totally untested. It should work but consider it experimental. 
- **Background layer quirks:** Objects in the background layer sometimes move jerkier than intended by the vanilla game. 
- **Windows Defender:** some antivirus programs flag `version.dll` because it loads
  into the game. Every proxy DLL fix gets this false positive. You can build the fix
  from source if you'd rather not trust the download.
- **Alt-Tab:** if the game opens at the wrong size at an unusual resolution, Alt-Tab
  out and back in.
  ';

## Reporting a problem

1. Set `Trace=1` in the `[Debug]` section of the INI.
2. Play until the problem shows, then quit.
3. Send `IsletsUltrawideFix.log` (next to `Islets.exe`) with a screenshot, your
   screen resolution and your store. A save would help as well. 

Set `Trace` back to `0` afterwards. It writes a lot.

## Building from source

You need Git, Visual Studio 2022 (C++ desktop workload) and CMake.

```
git clone --recursive <this repository's URL>
cd <the cloned folder>
powershell -ExecutionPolicy Bypass -File build.ps1
```

This builds both the x86 and x64 DLLs into `build32\bin\Release` and
`build\bin\Release`, and runs the tests. The tests that read the game's exe look for
it in the default Steam and Epic folders. Set `ISLETS_STEAM_EXE` or `ISLETS_EXE` to
point elsewhere; without the game they're skipped.

## AI use disclosure

This fix was written with the help of an AI assistant (Claude), which
did the reverse engineering and wrote the code. I directed the work, set the
goals, and tested every build in the game on Steam, GOG and Epic, at 21:9 and 16:10.

## License

MIT. See `LICENSE`.

## Credits

- **Errant**: direction and testing.
- **Kyle Thompson**: Islets.
- **MinHook** (Tsuda Kageyu): the function hooking library, BSD 2-Clause License
  (see `third_party/minhook/LICENSE.txt`).
