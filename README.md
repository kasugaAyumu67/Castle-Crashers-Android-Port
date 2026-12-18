# Castle Crashers Android Port

Android port of Castle Crashers (the original, classic look). A portable C core runs the game's own
ActionScript and SWF content from **your own copy** of the game. Nothing from the game is included in this repository.

Build: GitHub Actions (`.github/workflows/android.yml`) builds a debug APK on every push. No local toolchain is needed.

## Your game data

You need your own copy of Castle Crashers (Steam, PC). Import it on the phone the first time the app starts:
pick a `.zip` with the game's folders. The zip must contain `game/MAIN.swf`, either at its root or inside one
wrapper folder. Expected layout inside the zip:

```
game/        (MAIN.swf, MENU.swf, PLAYER.swf, ...)
levels/      (LEVEL1.swf, ...)
fonts/       synjUnicode_20.fnt, synjUnicode_20_0.dds
sfx/         *.mp3
music/       *.mp3
strings_en.txt
strings_help_en.txt
```

The data is stored in the app's private folder. Please don't ask for or share game files.

## Layout

| Path | What |
| --- | --- |
| `core/` | Portable engine: AVM1 interpreter, SWF loader, Castle Crashers host, collisions. Shared with other frontends. |
| `android/` | Gradle project: importer, start screen, game activity, JNI bridge. |
| `android/app/src/main/cpp/` | CMake for `libccandroid.so`, built against `core/`. |

## Status

- [x] Core copied from cc-vita and building (host link needs only zlib).
- [x] Android project, JNI bridge, zip importer, first-run screen.
- [x] Game activity reads the stage size from the player's `MAIN.swf`.
- [ ] Renderer on OpenGL ES (draw lists from `core/src/render.c`).
- [ ] Ultrawide without stretching: the stage keeps its height and shows more scenery on the sides.
- [ ] Resolution modes: device, 16:9, 4:3.
- [ ] Audio (sfx and music) on Android.
- [ ] Editable touch controls (size, opacity, position), using the layout art.
- [ ] Button mapping as in the in-game Controls page.

## License

The code is under the MIT License, see `LICENSE`, and third-party notices are in `NOTICE.md`.
Castle Crashers and all its art, audio, data and names belong to The Behemoth. They are not part of this project.
