# Castle Crashers Android Port

Android port of Castle Crashers (the original, classic look). A portable C core runs the game's own
ActionScript and SWF content from **your own copy** of the game. Nothing from the game is included in this repository.

Build: GitHub Actions (`.github/workflows/android.yml`) builds a debug APK on every push. No local toolchain is needed.

## Your game data

You need your own copy of Castle Crashers (Steam, PC). Import it on the phone the first time the app starts:
pick a `.zip` with the game's folders. The zip must contain `game/MAIN.swf`, either at its root or inside one
wrapper folder. Expected layout inside the zip:

```
game/        (MAIN.swf, MENU.swf, PLAYER.swf, PAUSE.swf, LOADING.swf, ...)
levels/      (LEVEL1.swf, ...)
sounds/      sounds.swf          <- the scripts load ../sounds/sounds.swf
lobby/       lobby.swf           <- the scripts load ../lobby/lobby.swf
fonts/       synjUnicode_20.fnt, synjUnicode_20_0.dds
sfx/         *.mp3
music/       *.mp3
strings_en.txt
strings_help_en.txt
```

`sounds/` and `lobby/` sit next to `game/`, the same as in the game's own folder. Without them the
title and the menus don't load: the game stays on a fallback level. The game log (`game_log.txt`)
lists them as `MISSING` when they are absent.

The data is stored in the app's private folder. Please don't ask for or share game files.

## Instalar encima (sin desinstalar)

Cada build de CI lleva una firma y un número de versión: Android solo instala una versión encima de otra si la firma es la misma y el número es mayor. Para eso hay una clave de firma fija, guardada en los secretos del repositorio (no en el código).

Hacer una vez (en el PC, con el JDK instalado):

```
keytool -genkeypair -v -keystore cc-release.jks -alias ccandroid -keyalg RSA -keysize 2048 -validity 10000
```

Luego, en GitHub, Settings > Secrets and variables > Actions, crear:

- `CC_KEYSTORE_B64`: el archivo en base64. En PowerShell: `[Convert]::ToBase64String([IO.File]::ReadAllBytes("cc-release.jks"))`
- `CC_KEYSTORE_PASSWORD`: la contraseña del almacén.
- `CC_KEY_ALIAS`: `ccandroid`
- `CC_KEY_PASSWORD`: la contraseña de la clave.

Guarda `cc-release.jks` en un lugar seguro: si lo pierdes, ya no podrás actualizar encima. Una sola vez hay que desinstalar la app, porque la versión actual está firmada con otra clave; a partir de ahí las actualizaciones se instalan encima.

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
- [ ] Verified on a device: nothing has been run on a phone yet (host tests and syntax checks only). Needs a test with the player's data.
- [x] Audio (sfx and music): `audio_android.c` implements the Vita's `audio.h` through JNI; `AudioBridge.java` plays the player's MP3s with SoundPool (effects) and MediaPlayer (music). Not run on a device yet.
- [x] Touch controls from the player's layout (`core/src/touch_layout.c`): joystick with walk and run, item bar swipes (R2/L2), A, Y, X, DEF, MAG, map, pause. Host tests in `core/tests/`.
- [~] Pause and map buttons: Start (pause) and Select (map) open the pause menu on each press; the map button opens it on Exit To Map. Not run on a device yet; if they still do nothing, `game_log.txt` shows `nopause=` and `level=` in each heartbeat.
- [ ] Start screen: the game still starts in the first level instead of the title (MENU.swf's title is not wired into the start; see `cc_menu_attach` and `cc_title_vignettes`, which nothing calls yet).
- [x] Touch art: face buttons from the game's own PAUSE.swf clips; joystick, item bar, map and pause from the player's PNGs in `android/app/src/main/assets/touch/`.
- [x] Editing the touch layout (move, size, opacity) inside the game's own Help & Options: Settings > Touch Controls opens the editor (`core/src/touch_editor.c`); the layout is saved to `touch.txt`. The editor's highlight is drawn; the controls are the touch buttons themselves. Not run on a device yet.
- [x] Resolution choice (ultrawide by default, 16:9, 4:3) as the "Screen" row in the game's Settings page, applied at once and kept in `settings.txt`. Not run on a device yet.
- [~] Button mapping: the Controls page is reachable in the pause menu and its layout is saved in `settings.txt`. Not verified that it remaps the touch and gamepad inputs; gamepad sticks not done.
- [~] Current item icon in the item bubble, from the player's own copy of the game. Not drawn yet: each level start writes the HUD and player clips with their `equippeditem` to `game_log.txt` (`--- level start` and `equipped:` lines); the icon's clip name comes from that log.
- [ ] HUD placement on wide screens and the level camera: check that the levels draw the scenery beyond the stage.
- [ ] Heat shimmer effect (Vita-only shader path, not ported).

## Tests (host, no device)

```
cd core
SRCS=$(ls src/*.c | grep -v -e '/main.c$' -e audio.c -e lobby.c -e net.c -e netplay.c -e upnp.c -e trophies.c)
for t in touch_layout_test view_fit_test touch_editor_test pause_flow_test; do
  gcc -std=gnu11 -O1 -w -Isrc -Ithird_party/libtess2/Include -Ithird_party/stb -o /tmp/$t tests/$t.c $SRCS third_party/libtess2/Source/*.c -lz -lm && /tmp/$t
done
```

## License

The code is under the MIT License, see `LICENSE`, and third-party notices are in `NOTICE.md`.
Castle Crashers and all its art, audio, data and names belong to The Behemoth. They are not part of this project.
