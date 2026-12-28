#!/bin/sh
# Build the phone version of Galtzagorriak with the plain Android SDK and NDK:
# no Gradle, nothing downloaded.  Needs platform android-35, build-tools 35.0.0,
# an NDK (ANDROID_NDK_HOME), a JDK 17 or newer, make and python3.
# Output: build/galtzagorriak.apk, signed with a local key in signing/ (made on
# the first run; never committed).
set -eu
cd "$(dirname "$0")"
SDK="${ANDROID_HOME:-$HOME/Android/Sdk}"
NDK="${ANDROID_NDK_HOME:?set ANDROID_NDK_HOME to an NDK}"
BT="$SDK/build-tools/35.0.0"
JAR="$SDK/platforms/android-35/android.jar"
CLANG="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android33-clang"
SYNC=../src/lib/galtzcity/sync.h
GAME=$(sed -n 's/^#define CS_GAME[[:space:]]*0x\([0-9A-Fa-f]*\).*/\1/p' "$SYNC")
GAME=$(printf '%d' "0x$GAME")
# the app's own fixes of the same game: 1 more each time, 0 for a new game
FIX=2
VERSION_CODE=$((GAME * 100 + FIX))
VERSION_NAME=$(printf '%d.%d.%d' $((GAME >> 8)) $((GAME & 255)) "$FIX")

# a new folder each time, so nothing of an earlier build gets in
mkdir -p build
OUT=$(mktemp -d build/app.XXXXXX)
mkdir -p "$OUT/gen" "$OUT/classes" "$OUT/dex" "$OUT/lib/arm64-v8a"

make data B=build/engine
make build/engine-arm64/loti B=build/engine-arm64 CC="$CLANG" \
    CFLAGS="-O2 -Wall -std=c99 -fPIE" LDFLAGS="-pie -Wl,-z,max-page-size=16384"
cp build/engine-arm64/loti "$OUT/lib/arm64-v8a/libloti.so"

"$BT/aapt2" compile --dir res -o "$OUT/res.zip"
"$BT/aapt2" link -I "$JAR" --manifest AndroidManifest.xml -o "$OUT/unsigned.apk" "$OUT/res.zip" \
    -A build/engine/data --java "$OUT/gen" --min-sdk-version 33 --target-sdk-version 35 \
    --version-code "$VERSION_CODE" --version-name "$VERSION_NAME"

# Against Android's own classes only: with -cp the JDK's come first, and what a
# phone does not have compiles and then ends the app.
javac -Xlint:all -Xlint:-options -Werror -source 8 -target 8 -encoding UTF-8 \
    -bootclasspath "$JAR:$BT/core-lambda-stubs.jar" \
    -d "$OUT/classes" $(find src "$OUT/gen" -name '*.java')

"$BT/d8" --release --min-api 33 --lib "$JAR" --output "$OUT/dex" \
    $(find "$OUT/classes" -name '*.class')
(cd "$OUT/dex" && zip -q -X ../unsigned.apk classes.dex)
(cd "$OUT" && zip -q -X unsigned.apk lib/arm64-v8a/libloti.so)
"$BT/zipalign" -p -f 4 "$OUT/unsigned.apk" "$OUT/aligned.apk"

if [ ! -f signing/release.jks ]; then
    mkdir -p signing && chmod 700 signing
    (umask 077; od -An -N24 -tx1 /dev/urandom | tr -d ' \n' > signing/password)
    keytool -genkeypair -keystore signing/release.jks -storepass:file signing/password \
        -alias loti -keyalg EC -groupname secp256r1 -validity 10000 \
        -dname "CN=Galtzagorriak" >/dev/null 2>&1
    chmod 600 signing/release.jks
fi
"$BT/apksigner" sign --ks signing/release.jks --ks-pass file:signing/password \
    --out build/galtzagorriak.apk "$OUT/aligned.apk"
"$BT/apksigner" verify build/galtzagorriak.apk
ls -l build/galtzagorriak.apk
