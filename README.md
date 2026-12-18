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

- [x] Core copied from cc-vita, building on the host (link needs only zlib).
- [x] Android project, JNI bridge, zip importer, first-run screen.
- [x] Ultrawide without stretching: the stage keeps its height, extra width shows the level (`core/src/view_fit.c`, host test in `core/tests/`).
- [x] Screen modes in the math: device, 16:9, 4:3.
- [x] Game loop as on the Vita (`game.c`): loads MAIN.swf, ticks at 30 a second, draws each frame.
- [x] OpenGL ES 3 renderer with stencil masks and tinted textures (`gl_draw.c`), syntax-checked against the Khronos headers.
- [ ] Verified on a device: nothing has been run on a phone yet. Needs a test with the player's data.
- [ ] Mode switch in the game's own options page (16:9 and 4:3 are read from settings, no UI yet).
- [ ] Audio (sfx and music): `audio.c` is Vita-only and not ported yet.
- [x] Touch controls from the player's layout (`core/src/touch_layout.c`): joystick with walk and run, item bar swipes (R2/L2), A, Y, X, DEF, MAG, map, pause. Host tests in `core/tests/`.
- [x] Touch art: face buttons from the game's own PAUSE.swf clips; joystick, item bar, map and pause from the player's PNGs in `android/app/src/main/assets/touch/`.
- [~] Editing the touch layout (move, size, opacity) inside the game's own Help & Options pages. Core done: the Settings row "Touch Controls" (`help_book.c`) and the editor (`core/src/touch_editor.c`, host tests in `core/tests/touch_editor_test.c`). Not yet wired: the pause/Help & Options flow (cc-vita `main.c`) isn't running on Android, so the row can't be reached in-game, and the editor isn't drawn.
- [~] Resolution choice (device, 16:9, 4:3) as a row in the game's Settings page. Core done: the "Screen" row (`help_book.c`, `HB_SCREEN_*` match `ViewMode`). Not yet wired: the pause/Help & Options flow isn't running on Android, and the chosen value isn't saved or applied from the row yet.
- [ ] Button mapping as in the in-game Controls page; gamepad sticks.
- [ ] HUD placement on wide screens and the level camera: check that the levels draw the scenery beyond the stage.
- [ ] Heat shimmer effect (Vita-only shader path, not ported).

## Tests (host, no device)

```
cd core
SRCS=$(ls src/*.c | grep -v -e '/main.c$' -e audio.c -e lobby.c -e net.c -e netplay.c -e upnp.c -e trophies.c)
for t in touch_layout_test view_fit_test touch_editor_test; do
  gcc -std=gnu11 -O1 -w -Isrc -Ithird_party/libtess2/Include -Ithird_party/stb -o /tmp/$t tests/$t.c $SRCS third_party/libtess2/Source/*.c -lz -lm && /tmp/$t
done
```

## License

The code is under the MIT License, see `LICENSE`, and third-party notices are in `NOTICE.md`.
Castle Crashers and all its art, audio, data and names belong to The Behemoth. They are not part of this project.
