#!/usr/bin/env bash
# Builds the Android APK (arm64-v8a) of the Geometry Wars: Galaxies port without Gradle:
# SDL2 + the port with the NDK, SDL's Java glue with javac/d8, then aapt2, zipalign
# and apksigner. Needs the generated C++ (build/gen, from tools/build_port.py) and
# your own image in ../rom. The APK embeds that image: keep it to yourself.
#
#   tools/android/build_apk.sh            # -> ../work/apk/GWGalaxies.apk
#
# Environment: ANDROID_SDK (default ~/Android/sdk), ANDROID_NDK (newest under the SDK),
# SDL2_SRC (default ~/Android/src/SDL2-2.30.12), VERSION_CODE / VERSION_NAME.
set -euo pipefail

PORT="$(cd "$(dirname "$0")/../.." && pwd)"
PROJECT="$(dirname "$PORT")"
SDK="${ANDROID_SDK:-$HOME/Android/sdk}"
NDK="${ANDROID_NDK:-$(ls -d "$SDK"/ndk/* | sort -V | tail -1)}"
BUILD_TOOLS="$(ls -d "$SDK"/build-tools/* | sort -V | tail -1)"
PLATFORM_JAR="$(ls -d "$SDK"/platforms/android-*/android.jar | sort -V | tail -1)"
SDL2_SRC="${SDL2_SRC:-$HOME/Android/src/SDL2-2.30.12}"
VERSION_CODE="${VERSION_CODE:-1}"
VERSION_NAME="${VERSION_NAME:-0.1}"
MIN_SDK=24
TARGET_SDK=34
OUT="$PORT/build/android"
STAGE="$OUT/apk-stage"
APK_DIR="$PROJECT/work/apk"
ROM="$(ls "$PROJECT"/rom/*.nds | head -1)"
export PATH="$PORT/.venv/bin:$PATH"

step() { printf '\n== %s\n' "$*"; }

[[ -f "$PORT/build/gen/arm9/fn_table.cpp" ]] || { echo "missing build/gen: run tools/build_port.py first" >&2; exit 1; }
[[ -f "$ROM" ]] || { echo "missing ../rom/*.nds" >&2; exit 1; }

step "SDL2 for arm64-v8a"
if [[ ! -f "$OUT/sdl2/lib/libSDL2.so" ]]; then
  cmake -S "$SDL2_SRC" -B "$OUT/sdl2-build" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a \
    -DANDROID_PLATFORM=$MIN_SDK -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$OUT/sdl2" \
    -DSDL_STATIC=OFF -DSDL_SHARED=ON -DSDL_TEST=OFF >/dev/null
  cmake --build "$OUT/sdl2-build" -j "$(nproc)" >/dev/null
  cmake --install "$OUT/sdl2-build" >/dev/null
fi

step "Game library (libmain.so) for arm64-v8a"
cmake -S "$PORT" -B "$OUT/arm64" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=$MIN_SDK -DANDROID_STL=c++_static -DCMAKE_BUILD_TYPE=Release \
  -DDQ9_GENERATED_DIR="$PORT/build/gen" -DSDL2_DIR="$OUT/sdl2/lib/cmake/SDL2" \
  -DCMAKE_FIND_ROOT_PATH="$OUT/sdl2" -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON \
  -DCMAKE_EXE_LINKER_FLAGS=-static >/dev/null
cmake --build "$OUT/arm64" --target dq9 galaxies_check dsr_core_tests -j "$(nproc)"

step "Java glue (SDLActivity)"
rm -rf "$STAGE" && mkdir -p "$STAGE/classes" "$STAGE/dex" "$STAGE/lib/arm64-v8a" "$STAGE/assets" "$STAGE/res"
javac -nowarn --release 11 -classpath "$PLATFORM_JAR" -d "$STAGE/classes" \
  $(find "$SDL2_SRC/android-project/app/src/main/java" "$PORT/android/java" -name '*.java') 2>"$STAGE/javac.log" \
  || { cat "$STAGE/javac.log" >&2; exit 1; }
"$BUILD_TOOLS/d8" --release --min-api $MIN_SDK --lib "$PLATFORM_JAR" --output "$STAGE/dex" \
  $(find "$STAGE/classes" -name '*.class')

step "Resources, icon and assets"
cp -r "$PORT/android/res/." "$STAGE/res/"
for density in mdpi:48 hdpi:72 xhdpi:96 xxhdpi:144 xxxhdpi:192; do
  name="${density%%:*}"; size="${density##*:}"
  mkdir -p "$STAGE/res/mipmap-$name"
  # A neon claw ship on black, drawn at 4x and downsampled.
  big=$((size * 4))
  convert -size ${big}x${big} xc:black -fill none -stroke '#9dff6a' -strokewidth $((big / 16)) \
    -draw "polyline $((big*22/100)),$((big*28/100)) $((big*50/100)),$((big*74/100)) $((big*78/100)),$((big*28/100))" \
    -draw "polyline $((big*36/100)),$((big*30/100)) $((big*50/100)),$((big*52/100)) $((big*64/100)),$((big*30/100))" \
    -resize ${size}x${size} "$STAGE/res/mipmap-$name/ic_launcher.png"
done
"$BUILD_TOOLS/aapt2" compile --dir "$STAGE/res" -o "$STAGE/res.zip"
cp "$ROM" "$STAGE/assets/galaxies.nds"
cp "$PORT/build/gen/abi.ini" "$STAGE/assets/abi.ini"

step "Native libraries"
STRIP="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
"$STRIP" --strip-unneeded -o "$STAGE/lib/arm64-v8a/libSDL2.so" "$OUT/sdl2/lib/libSDL2.so"
"$STRIP" --strip-unneeded -o "$STAGE/lib/arm64-v8a/libmain.so" "$OUT/arm64/game/libmain.so"

step "Package and sign"
"$BUILD_TOOLS/aapt2" link -o "$STAGE/unsigned.apk" -I "$PLATFORM_JAR" \
  --manifest "$PORT/android/AndroidManifest.xml" --min-sdk-version $MIN_SDK --target-sdk-version $TARGET_SDK \
  --version-code "$VERSION_CODE" --version-name "$VERSION_NAME" -A "$STAGE/assets" "$STAGE/res.zip"
python3 -I - "$STAGE" <<'PY'
import sys, zipfile
from pathlib import Path
stage = Path(sys.argv[1])
with zipfile.ZipFile(stage / "unsigned.apk", "a", zipfile.ZIP_DEFLATED) as apk:
    apk.write(stage / "dex/classes.dex", "classes.dex")
    for lib in sorted((stage / "lib").rglob("*.so")):
        apk.write(lib, lib.relative_to(stage).as_posix())
PY
"$BUILD_TOOLS/zipalign" -f -P 16 4 "$STAGE/unsigned.apk" "$STAGE/aligned.apk"
KEYSTORE="$OUT/debug.keystore"
if [[ ! -f "$KEYSTORE" ]]; then
  keytool -genkeypair -keystore "$KEYSTORE" -storepass android -keypass android -alias port \
    -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=GW Galaxies port" >/dev/null 2>&1
fi
mkdir -p "$APK_DIR"
"$BUILD_TOOLS/apksigner" sign --ks "$KEYSTORE" --ks-pass pass:android --key-pass pass:android \
  --out "$APK_DIR/GWGalaxies.apk" "$STAGE/aligned.apk"
"$BUILD_TOOLS/apksigner" verify "$APK_DIR/GWGalaxies.apk"
ls -l "$APK_DIR/GWGalaxies.apk"
echo "Personal use only: this APK contains your cartridge image."
