#!/bin/sh
# Build the Zarata companion app with the plain Android SDK tools: no Gradle,
# nothing downloaded.  Needs the SDK (platform android-35, build-tools 35.0.0;
# ANDROID_HOME or ~/Android/Sdk) and a JDK 17 or newer.
# DEBUG=1 makes it debuggable (adb run-as, to put test logs into its folder).
# Output: build/zarata.apk, signed with a local key in signing/ (made on the
# first run; never committed).
set -eu
cd "$(dirname "$0")"
SDK="${ANDROID_HOME:-$HOME/Android/Sdk}"
BT="$SDK/build-tools/35.0.0"
JAR="$SDK/platforms/android-35/android.jar"
VERSION_CODE=2
VERSION_NAME=0.2

rm -rf build/app
mkdir -p build/app/gen build/app/classes build/app/dex

"$BT/aapt2" compile --dir res -o build/app/res.zip
"$BT/aapt2" link -I "$JAR" --manifest AndroidManifest.xml -o build/app/unsigned.apk build/app/res.zip \
    --java build/app/gen --min-sdk-version 31 --target-sdk-version 35 \
    --version-code "$VERSION_CODE" --version-name "$VERSION_NAME" ${DEBUG:+--debug-mode}

# Against Android's own classes only: with -cp the JDK's come first, and what a
# phone does not have compiles and then ends the app.
javac -Xlint:all -Xlint:-options -Werror -source 8 -target 8 -encoding UTF-8 \
    -bootclasspath "$JAR:$BT/core-lambda-stubs.jar" \
    -d build/app/classes $(find src build/app/gen -name '*.java')

"$BT/d8" --release --min-api 31 --lib "$JAR" --output build/app/dex \
    $(find build/app/classes -name '*.class')
(cd build/app/dex && zip -q -X ../unsigned.apk classes.dex)
"$BT/zipalign" -p -f 4 build/app/unsigned.apk build/app/aligned.apk

if [ ! -f signing/release.jks ]; then
    mkdir -p signing && chmod 700 signing
    (umask 077; od -An -N24 -tx1 /dev/urandom | tr -d ' \n' > signing/password)
    keytool -genkeypair -keystore signing/release.jks -storepass:file signing/password \
        -alias zarata -keyalg EC -groupname secp256r1 -validity 10000 \
        -dname "CN=Zarata" >/dev/null 2>&1
    chmod 600 signing/release.jks
fi
"$BT/apksigner" sign --ks signing/release.jks --ks-pass file:signing/password \
    --out build/zarata.apk build/app/aligned.apk
"$BT/apksigner" verify build/zarata.apk
ls -l build/zarata.apk
