# Auto Macro (Geode, iOS-ready)

## What it does
1. Detects the level when you enter it (`PlayLayer::init`).
2. Looks in `<mod save dir>/macros/` for `<levelID>.macro` (also `<levelID>_*.macro`, `<levelID>-*.macro`; newest file wins).
3. Loads it automatically - no confirmation dialog (only an optional small toast).
4. Plays it automatically on every attempt (restarts with each respawn).

Local/editor levels use `local_<levelName>.macro`.

## xdBot integration (v1.1)
- **Record with xdBot** (turn on its Record, play, save the macro). **Playback is done by this mod**: next time you enter that level, the macro is found, loaded and played automatically. Do not also enable xdBot's Play/Record while this mod is playing.
- Search order: own `.macro` files first, then xdBot macros. Files are matched by the **level ID stored inside the .gdr**, so the file name doesn't matter. Local levels match by level name.
- Folders searched: the "Extra macro folder" setting, xdBot's save dir `macros/` (`zilko.xdbot`), and the sibling `zilko.xdbot/macros` folder next to this mod's save dir. If xdBot uses a different folder on your device, paste its full path into the setting.
- Supported: xdBot's `.gdr` (GDR v1, MessagePack) and `.gdr.json`. Not supported: the newer binary GDR2 (starts with "GDR"). Re-save from xdBot as `.gdr.json` if needed.
- xdBot-specific data (practice/frame fixes, frame offset) is ignored; only the click inputs are replayed, so accuracy can be lower than xdBot's own playback.
- Own recorder (`auto-record`) is off by default and disabled while xdBot is loaded.

## Macro format (plain text)
```
AUTOMACRO1 <levelKey>
<frame> <button> <down 0/1> <player2 0/1>
```
See `example-macros/`. This is its own format; Mega Hack / GDR / other bot formats are not read.

## Building for iOS (no Mac needed)
1. Create a GitHub repo and upload everything in this folder.
2. Edit `mod.json`: change `id` and `developer`.
3. Go to Actions -> "Build iOS" -> Run workflow.
4. Download the `Build Output` artifact, unzip it, and take the `.geode` file.
5. Put the `.geode` into the Mods folder of your Geode install (Geode iOS launcher: https://github.com/geode-sdk/ios-launcher) or install it from the Geode menu in-game, then restart.

Local build (Mac): install Geode CLI + SDK, then `geode build --platform ios`.

## Notes
- The xdBot parser was written from the public GDR spec and tested on sample files, not on real xdBot macros. If a macro isn't picked up, check the Geode log for `xdBot macro` lines.
- `mod.json` targets Geode 5.11.2 / GD 2.2081 (shown as 2.208 in the Geode UI). If your Geode/GD version differs, update the `geode` and `gd` fields (and bindings).
- Playback is frame-exact only if physics/TPS match the recording.
- Don't use macros to submit completions to leaderboards or rated-level stats; keep it for personal/practice use.
