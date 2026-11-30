# Geometry Wars: Galaxies (DS) — port nativo con controles de doble stick

Objetivo: jugar a *Geometry Wars: Galaxies* (Nintendo DS, versión europea) como programa nativo, primero en PC y después en **Android**, con la pantalla superior a pantalla completa y **controles de doble stick a 360°** (mando físico o sticks táctiles).

## Estructura
- `port/`: fork de [DQ9-Remastered](https://github.com/dq9-remastered/DQ9-Remastered) (recompilador estático ARM→C++ + runtime del hardware DS + frontend SDL2 + host Godot). La copia original sin tocar está en `vendor/DQ9-Remastered` (repo git propio; sirve para comparar con `diff`).
- `port/game/galaxies_controls.{h,cpp}`: el enganche de los sticks. Es lo único específico de este juego.
- `port/tools/galaxies/`: herramientas de este port (partidas guionizadas y desensamblador).
- `rom/`, `work/`, `port/extracted/`, `port/build/`: datos del juego y derivados. **Nunca se versionan ni se publican** (están en `.gitignore`).
- `vendor/ndsrecomp`: otro recompilador de DS, solo como referencia.

## Compilar
```sh
cd port
PATH="$PWD/.venv/bin:$PATH" .venv/bin/python -m cmake --build build/game -j 8          # todo
PATH="$PWD/.venv/bin:$PATH" .venv/bin/python -m cmake --build build/game --target dq9 -j 8
```
El C++ generado (`build/gen`) ya existe. Regenerarlo desde la ROM: `tools/build_port.py --rom ../rom/*.nds` (tarda unos minutos).

## Ejecutar
```sh
# con ventana (desde Galaxies/)
./port/build/game/game/dq9 --rom rom/*.nds --abi-config port/build/gen/abi.ini --language es
# sin ventana, guionizado, con capturas (salida en work/runs/NOMBRE)
python3 port/tools/galaxies/run_scripted.py NOMBRE 4800 1200,4799 MOVE:4600:4700:866:-500 AIM:4600:4700:-940:342
```
`run_scripted.py` arranca con una partida nueva y llega al primer nivel hacia el fotograma 4300. `EXTRA=--dump-ram` vuelca la RAM principal (`frame_N_mainram.bin`, base `0x02000000`). Las capturas `.ppm` se convierten con ImageMagick (`montage`, `convert`). **Mira siempre las imágenes antes de sacar conclusiones.**

## Tests
```sh
cd port/build/game && ../../.venv/bin/ctest -j 8        # 34 tests C++ (4 se omiten sin ROM/Godot)
cd port && .venv/bin/python -m unittest discover -s tests -p 'test_*.py'   # herramientas
```
`test_integrate_batch` falla si `ninja` no está en el PATH (también pasa en upstream).

## Reglas aprendidas (importante)
- **No uses parches `DSR_*` de DeepSeek** (`DSR_STUB_FILEVAL`, `DSR_FAKE_TAG8`, `DSR_WIFI_IRQ`, inyección de pulsaciones en `main.cpp`): se eliminaron. `DSR_STUB_FILEVAL` machacaba la cabecera de la fuente y dejaba **todo el texto invisible**. De ahí salió el falso diagnóstico de "fallo de render y controles". El "menú congelado" era el aviso *"Entry Denied: you need 10000 Geoms"* (galaxia BETA bloqueada).
- El único arreglo del runtime que Galaxies necesita es el **re-disparo de la DMA del cartucho por palabra** (`GameCard::set_dma_word_retrigger`, activo por defecto; `MachineConfig::card_dma_word_retrigger`). Sin él, la pantalla se queda en negro. Los dos modos tienen test en `runtime/core/tests/core_tests.cpp`.
- Para enganchar código del juego: `Machine::replace_function(cpu, módulo, dir, hash, nueva, &original)` comprueba el hash de los bytes originales y devuelve la función original, para poder **envolverla** en vez de reescribirla. El hash está en `build/gen/arm9/fn_table.cpp`.
- Para encontrar qué escribe en una dirección: `DSR_WATCH=0x0231cf84:0x24` (sale en stderr como `[dsr-watch] ... pc=...`).
- El código generado no se edita a mano: se regenera.

## Datos del juego (ROM europea YGLP, módulo principal ARM9)
| Dirección | Qué es |
|---|---|
| `0x02014844` | rutina de entrada por ciclo de juego (30 Hz): lee KEYINPUT y construye los vectores. **Aquí se engancha el doble stick.** |
| `0x02013d5c` | cruceta (o A/B/X/Y en modo zurdo) → vector de movimiento, normalizado |
| `0x02013e94` | A/B/X/Y (o cruceta) → vector de disparo, 8 direcciones |
| `0x0201420c` | lápiz → vector de disparo (o de movimiento), cualquier ángulo |
| `0x021a8d60` | vector de movimiento `{x, y}` en coma fija 20.12 (`0x1000` = 1,0), +y hacia abajo |
| `0x021a8d68` | vector de disparo (mismo formato; distinto de cero = dispara) |
| `0x02016c5c` | actualización de la nave: si \|mov\|² > `0x333`, velocidad += mov × aceleración; rumbo hacia atan2 |
| `0x0231cf80` | objeto nave (en el primer nivel): +4/+8 posición, +0xC/+0x10 velocidad, +0x24 rumbo |
| `0x0208955c` | validación de la fuente NFTR (`fontu16.NFTR`); no la sustituyas |

## Controles (frontend SDL, `frontend.conf` en `~/.config/dq9-remastered/`)
- Stick izquierdo: movimiento a 360° (en los menús sigue funcionando como cruceta). Stick derecho: disparo a 360°. R3 alterna el modo lápiz de upstream.
- `twin_stick=1`, `analog_deadzone=7000` (zona muerta radial), `proportional_speed=0` (1 = la velocidad depende de cuánto empujes el stick).
- `touch_sticks=1` (por defecto en Android): mitad izquierda de la pantalla = joystick de movimiento, mitad derecha = joystick de disparo, centrados donde apoyas el dedo. `touch_stick_size=16` (% del lado corto).
- El guion de entrada (`--input-script`, `--record-input`) admite columnas analógicas opcionales: `frame máscara x y mov_x mov_y apunt_x apunt_y` (milésimas).

- Botones táctiles (con `touch_sticks=1`): A/B/X/Y en rombo arriba a la derecha, BOMB (= L, la bomba en DS) debajo y START arriba a la izquierda (`touch_button_layout`). El botón Atrás de Android es B.

## Android (APK arm64-v8a)
```sh
cd port && tools/android/build_apk.sh      # -> ../work/apk/GWGalaxies.apk (contiene la ROM: solo uso personal)
```
- Herramientas en `~/Android`: SDK (`sdk/`: NDK 30, build-tools 36.1, android-36), fuentes de SDL2 2.30.12 (`src/`) y `qemu/x/usr/bin/qemu-aarch64` (extraído del .deb, sin instalar).
- Sin Gradle: SDL2 y el port se compilan con el NDK (`build/android/`); `javac`, `d8`, `aapt2`, `zipalign` y `apksigner` (clave de depuración en `build/android/debug.keystore`). Paquete `port.gwgalaxies`, minSdk 24, targetSdk 34.
- `game/android_main.cpp`: `SDL_main` copia `galaxies.nds` y `abi.ini` de los assets al almacenamiento interno, fija `HOME`/`XDG_*`/`TMPDIR` y llama a `dq9_main`. El log va a `Android/data/port.gwgalaxies/files/galaxies-log.txt`.
- En Android, por defecto: solo la pantalla superior, a pantalla completa y en horizontal. Al pasar a segundo plano se guarda la partida.
- Cambio de contexto ARM64: `runtime/core/src/fiber_context_aarch64.S`.
- **Verificar sin móvil:** los ejecutables de `build/android/arm64` son estáticos. `TMPDIR=… qemu-aarch64 build/android/arm64/runtime/core/dsr_core_tests` y `qemu-aarch64 build/android/arm64/game/galaxies_check ROM abi.ini guion.txt FOTOGRAMAS DIR LISTA` producen las mismas imágenes, bit a bit, que `build/game/game/galaxies_check` en x86.
- Captura del aspecto en móvil: `SDL_VIDEODRIVER=dummy build/game/runtime/frontend/dsr_ui_screenshot_capture_test DIR [top.ppm]` → `DIR/touch/2400x1080.png`.
- El emulador de Android no se puede usar con aceleración hasta que el usuario esté en el grupo `kvm` (`sudo usermod -aG kvm ramn`).
- Pendiente: la carpeta de datos interna sigue llamándose `dq9-remastered` (no se ve desde fuera); el rendimiento real en el móvil está sin medir.
