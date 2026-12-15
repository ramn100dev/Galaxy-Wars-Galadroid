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
`run_scripted.py` arranca con una partida nueva: `MODE=galaxies` (por defecto) juega el primer nivel desde el fotograma ~4000 y `MODE=retro` entra en **Retro Evolved** (modo infinito con todos los tipos de enemigo; el mejor banco de pruebas) hacia el 3100. `EXTRA=--dump-ram` vuelca la RAM principal (`frame_N_mainram.bin`, base `0x02000000`). Las capturas `.ppm` se convierten con ImageMagick (`montage`, `convert`). **Mira siempre las imágenes antes de sacar conclusiones.**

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
- El código generado no se edita a mano: se regenera con el recompilador (unos 25 s):
  `.venv/bin/python -m recomp --manifest build/gen/arm9.manifest.json --out build/gen/arm9 --extra-entries title/extra_entries_arm9.txt` (y lo mismo con `arm7.manifest.json` → `build/gen/arm7`).
- **Guardado:** el chip es una **EEPROM de 64 KB**. `build/gen/abi.ini` lleva `[cartridge] backup_type = eeprom64k` (es el valor por defecto de `tools/build_port.py` en este fork). Con flash (el automático) el juego dice *"Unable to save game data"*.
- **Los cierres por `no recompiled ARM9 entry`** son fallos del recompilador (`recomp/emitter.py`), no del juego. Corregidos hasta ahora, con su test: tablas de saltos `add pc, pc, rX, lsl #2` cuyas entradas vacías son `bx lr` o `pop {…, pc}` (antes solo contaba los `b`), y `blx lr` (escribía `lr` antes de leer el destino). Para buscar más: comparar el `cmp` de cada tabla con los `case` generados (las 116 tablas del ARM9 cuadran) y jugar Retro Evolved durante mucho rato.
- **Android no permite `link()`** (enlaces duros) en los datos de la app: la copia de seguridad del guardado anterior se publicaba con `link()`, así que si ya había un `.sav`, el guardado nuevo no se escribía nunca ("SAVE FAILED"). Ahora hay alternativa (`rename_no_replace` en `periph.cpp`, test `test_save_backup_without_hard_links`). No uses `renameat2`: seccomp lo mata en Android antiguos.
- Textos del juego: `files/Lang*.bin`, entradas de 16 bytes desde 0x10 (`hash64`, desplazamiento **relativo a la entrada**, relleno). El código carga el hash como dos literales: buscarlos en `arm9.bin` lleva a la función que usa el texto.
- Si el runtime aborta, `dsr::set_fatal_report` recibe antes el motivo (Android lo muestra en pantalla).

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
| `0x021a9bbc` | `[0x021a9b54+0x68]`: "juego de Wii conectado". Abre la galaxia **LAMBDA** (si no: "To unlock connect to Wii Game"). Lo escribe `0x020d8734` y lo leen `0x020cb870`/`0x020cc130`; el enganche de entrada lo pone a 1 en cada ciclo |
| `0x021a9a3c` | `[0x021a8c8c+0xdb0]`: modo de la partida en curso: 0 Retro Evolved, 1 Galaxias, 4 Simultaneous, 5 Co-op, 6 Versus (9 en los menús). Con él, `galaxies::play_context` decide los controles táctiles |
| `0x021a54c0` | estado de pantalla: `0x10` jugando, `0x11` menú de pausa, `0x12` Game Over, `0x03` selección de dron y resultados (lo usa `galaxies::in_gameplay`). La rutina de entrada también se ejecuta en los menús. |

## Controles (frontend SDL, `frontend.conf` en `~/.config/dq9-remastered/`)
- Stick izquierdo: movimiento a 360° (en los menús sigue funcionando como cruceta). Stick derecho: disparo a 360°. R3 alterna el modo lápiz de upstream.
- `twin_stick=1`, `analog_deadzone=7000` (zona muerta radial), `proportional_speed=0` (1 = la velocidad depende de cuánto empujes el stick).
- `touch_sticks=1` (por defecto en Android): mitad izquierda de la pantalla = joystick de movimiento, mitad derecha = joystick de disparo, centrados donde apoyas el dedo. `touch_stick_size=16` (% del lado corto).
- El guion de entrada (`--input-script`, `--record-input`) admite columnas analógicas opcionales: `frame máscara x y mov_x mov_y apunt_x apunt_y` (milésimas).

- Botones táctiles (con `touch_sticks=1`; los coloca `touch_button_layout`):
  - Siempre: engranaje (ajustes) y START arriba a la izquierda.
  - En los menús: rombo A/B/X/Y amplio en la franja derecha.
  - Jugando: solo la bomba (= L), con icono, salvo con `touch_face_buttons_in_play=1`; en Simultaneous, también R. El frontend recibe el contexto con `Frontend::set_play_context(PlayContext)`.
  - El botón Atrás de Android: jugando es START (abre la pausa del juego); en los menús, B (en la pausa no la cierra); con los ajustes abiertos, los cierra. Se decide al empezar la pulsación (`frontend_detail::BackKey`), para que la pausa recién abierta no reciba una B.
  - **Atrás se lee de los eventos `SDL_KEYDOWN/KEYUP`, nunca de `SDL_GetKeyboardState`:** el gesto de Atrás manda la pulsación y la suelta a la vez (y Android puede retener las teclas mientras un dedo se mueve y soltarlas juntas), así que el estado nunca la ve pulsada. Cada pulsación dura al menos 6 sondeos (el juego lee a 30 Hz) y dos seguidas se separan. `GalaxiesActivity.dispatchKeyEvent` pasa `KEYCODE_BACK` a SDL directamente (salvo ratón y mandos) y `onBackPressed` cuenta como un toque.
- Menú de ajustes (engranaje; pausa el juego): A/B/X/Y al jugar, bomba con los botones de volumen (`volume_keys_bomb`, por JNI con `GalaxiesActivity.setVolumeKeysBomb`), velocidad proporcional y recorrido de los joysticks. Se guarda al momento en `frontend.conf`.

## Multijugador (inalámbrico DS por la red local)
- El juego usa la biblioteca **WM de NitroSDK 4.0**: el ARM9 manda órdenes al ARM7 por PXI (etiqueta 10) y el ARM7 maneja la radio, que no está emulada. `game/wm_link.{h,cpp}` **sustituye al servicio WM del ARM7** (las órdenes ENABLE, POWER_ON, SET_P_PARAM, START_PARENT, START_SCAN, START_CONNECT, START_MP, SET_MP_DATA, DISCONNECT…) y lleva las balizas y los datos MP por **UDP (puerto 29610)**. Las balizas van por difusión (*broadcast*) y los datos a la otra copia directamente.
- Se apoya en tres enganches genéricos del runtime: `Machine::set_arm9_pxi_hook`, `pxi_send_to_arm9` y `set_scanline_hook`.
- El comportamiento copia los fuentes del ARM7 de NitroSDK 4.2 (`vendor/nitrosdk-ref/libraries/wm/src/ARM7`, sin versionar): mismos cambios de `WMStatus`, mismos registros de *callback* y mismo orden. Las respuestas pasan de una en una por `fifo7to9`; el indicador `0x027FFF96` bit 0 (`wm_callback_control`) dice si el ARM9 la ha procesado.
- Offsets de las estructuras: `game/wm_layout.h`, generado con el volcado de diseño de clang para ARM (`-Xclang -fdump-record-layouts`). Comprobado contra el `WmInitCore`/`WmReceiveFifo` del juego (`WMi_SendCommand` en `0x02085d9c`).
- MP: el anfitrión sondea una vez por fotograma (línea 260); el cliente responde al recibir. Los puertos secuenciales (8-15) llevan números por destino, confirmación acumulativa y reenvío. Los demás no se reintentan, como en la DS.
- **Sincronía (importante):** el juego da por hecho que el sondeo y la respuesta llegan en el mismo fotograma, como en la DS. Si un dato llega un fotograma tarde, las dos copias simulan partidas distintas (el «fantasma» que veía el usuario). Por eso, en la línea 260, el anfitrión espera las respuestas y el invitado el sondeo, hasta 250 ms, reenviando cada 20 ms; el invitado repite su última respuesta si el sondeo le llega repetido. Si el otro calla dos veces seguidas, se deja de esperar hasta volver a oírlo. Para probar: `WM_EXTRA="delay=4,jitter=8,loss=5"` (ms de retardo por paquete). Sin la espera, con ese retardo las copias se separan en pocos segundos.
- Trampa encontrada: el cliente necesita `status->pwrMgtMode = 1` o `WMi_StartMP` devuelve ILLEGAL_STATE y el juego se desconecta nada más unirse.
- Probar dos copias en este equipo: `port/tools/galaxies/run_pair.sh NOMBRE FOTOGRAMAS DUMPS guion_host guion_invitado` (puertos 29610/29611 por localhost; `WM_EXTRA="loss=5"` simula pérdidas, `BASE=N` cambia los puertos para lanzar varias parejas a la vez y `EXTRA=--dump-ram` pasa opciones a dq9). En Co-op las vidas son compartidas. Los guiones se crean con `port/tools/galaxies/make_script.py`. Menú: *Multi Player › Host Game › Co-op* (el anfitrión) y *Multi Player › Find Game › Join* (el invitado). Probado: el cooperativo se mantiene idéntico en las dos copias (puntuación y vidas) con un 5 % de pérdidas, y si el invitado desaparece el anfitrión muestra «Communication error».
- Opciones: `--wm port=N`, `--wm peer=IP[:PUERTO]`, `--wm broadcast=0`, `--wm log=1`, `--wm off`; para pruebas: `loss=N`, `delay=MS` y `jitter=MS` (o `DSR_WM="k=v,..."`).
- Modos: en **Simultaneous**, R cambia el enemigo objetivo y L sigue siendo la bomba. Por eso, en ese modo, la interfaz táctil añade un botón R y «subir volumen» pasa a ser R. En **Versus**, el invitado no tiene nave: arrastra enemigos a la arena con el lápiz desde la pantalla de abajo (arriba solo sale una animación de ayuda). Por eso, en un dispositivo táctil y como invitado, se muestra la pantalla inferior a pantalla completa y el dedo hace de lápiz (`PlayContext::touch_screen_play`).
- Android: permisos INTERNET, CHANGE_WIFI_MULTICAST_STATE y WAKE_LOCK. `GalaxiesActivity` mantiene, mientras la app está en primer plano, un `MulticastLock` y un `WifiLock` de baja latencia, que evita el ahorro de energía de la wifi. Los dos móviles tienen que estar en la misma wifi (sin "aislamiento de clientes") o uno con zona wifi para el otro.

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
- Captura del aspecto en móvil: `SDL_VIDEODRIVER=dummy build/game/runtime/frontend/dsr_ui_screenshot_capture_test DIR [top.ppm]` → `DIR/touch/{menu,play,settings}-2400x1080.png`.
- El emulador de Android no se puede usar con aceleración hasta que el usuario esté en el grupo `kvm` (`sudo usermod -aG kvm ramn`).
- Pendiente: la carpeta de datos interna sigue llamándose `dq9-remastered` (no se ve desde fuera); el rendimiento real en el móvil está sin medir.
