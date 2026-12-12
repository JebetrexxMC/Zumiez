#!/usr/bin/env bash
# Zumiez - builds one universal APK (armeabi-v7a for older 32-bit devices + arm64-v8a for newer 64-bit devices).
# Needs: Android NDK (r26+; tested with r30), Android SDK build-tools 34 + platforms;android-34, JDK 17.
#   NDK=/path/to/android-ndk SDK=/path/to/sdk ./build.sh
set -euo pipefail
cd "$(dirname "$0")"
NDK="${NDK:-$HOME/tools/android-ndk-r30}"
SDK="${SDK:-$HOME/tools/sdk}"
BT="${BT:-$SDK/build-tools/34.0.0}"
PLATFORM_JAR="${PLATFORM_JAR:-$SDK/platforms/android-34/android.jar}"
MIN_SDK=21
OUT=build
DIST=../dist
TC="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
GLUE="$NDK/sources/android/native_app_glue"

rm -rf "$OUT"; mkdir -p "$OUT/apk/lib" "$DIST"

build_abi() {
    local abi="$1" triple="$2" extra="$3"
    local cxx="$TC/${triple}${MIN_SDK}-clang++" cc="$TC/${triple}${MIN_SDK}-clang"
    local o="$OUT/obj/$abi"; mkdir -p "$o" "$OUT/apk/lib/$abi"
    echo "== $abi"
    local flags="-O2 -fPIC -ffunction-sections -fdata-sections -fvisibility=hidden -DNDEBUG $extra"
    "$cc" $flags -I"$GLUE" -c "$GLUE/android_native_app_glue.c" -o "$o/glue.o"
    for f in main character ui audio; do
        "$cxx" -std=c++17 $flags -fno-exceptions -fno-rtti -Wall -Wno-unused-function -I"$GLUE" -Isrc -c "src/$f.cpp" -o "$o/$f.o" &
    done
    wait
    "$cxx" -shared -o "$OUT/apk/lib/$abi/libzumiez.so" "$o"/*.o \
        -u ANativeActivity_onCreate -Wl,--gc-sections -Wl,-z,max-page-size=16384 -Wl,--no-undefined -s \
        -static-libstdc++ -landroid -lEGL -lGLESv3 -lOpenSLES -llog -lm
}
build_abi armeabi-v7a armv7a-linux-androideabi "-march=armv7-a -mfpu=neon -mfloat-abi=softfp -mthumb"
build_abi arm64-v8a aarch64-linux-android ""

echo "== java (fullscreen activity)"
mkdir -p "$OUT/classes" "$OUT/dex"
javac --release 8 -nowarn -cp "$PLATFORM_JAR" -d "$OUT/classes" java/com/jebetrexxmc/zumiez/*.java 2>&1 | grep -v "^warning: \[options\]" || true
"$BT/d8" --min-api $MIN_SDK --lib "$PLATFORM_JAR" --output "$OUT/dex" $(find "$OUT/classes" -name '*.class')

cat > "$OUT/AndroidManifest.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<manifest xmlns:android="http://schemas.android.com/apk/res/android"
    package="com.jebetrexxmc.zumiez" android:versionCode="15" android:versionName="0.12.2">
    <uses-sdk android:minSdkVersion="$MIN_SDK" android:targetSdkVersion="34" />
    <uses-feature android:glEsVersion="0x00030000" android:required="true" />
    <application android:label="Zumiez" android:hasCode="true" android:resizeableActivity="true" android:allowBackup="false"
        android:theme="@android:style/Theme.Black.NoTitleBar.Fullscreen" android:extractNativeLibs="true">
        <activity android:name="com.jebetrexxmc.zumiez.ZumiezActivity" android:label="Zumiez" android:exported="true"
            android:screenOrientation="sensorLandscape" android:launchMode="singleTask"
            android:configChanges="orientation|screenSize|screenLayout|keyboardHidden|keyboard|navigation|uiMode|smallestScreenSize|density">
            <meta-data android:name="android.app.lib_name" android:value="zumiez" />
            <meta-data android:name="android.max_aspect" android:value="3.0" />
            <intent-filter>
                <action android:name="android.intent.action.MAIN" />
                <category android:name="android.intent.category.LAUNCHER" />
            </intent-filter>
        </activity>
        <meta-data android:name="android.max_aspect" android:value="3.0" />
    </application>
</manifest>
EOF

echo "== package"
# 0.12.0: the game loads world / character textures from assets/tex<size>/ (Tools/textures/make_tiers.py), so the
# full-size originals listed in assets/tiers.txt stay in the repo as the source but are left out of the APK
rm -rf "$OUT/assets"; cp -r assets "$OUT/assets"
while IFS= read -r t; do [ -n "$t" ] && rm -f "$OUT/assets/$t"; done < assets/tiers.txt
"$BT/aapt2" link -o "$OUT/base.apk" --manifest "$OUT/AndroidManifest.xml" -I "$PLATFORM_JAR" -A "$OUT/assets" \
    --min-sdk-version $MIN_SDK --target-sdk-version 34 -0 zmesh
( cd "$OUT/apk" && zip -q -r -0 ../base.apk lib )
( cd "$OUT/dex" && zip -q ../base.apk classes.dex )
"$BT/zipalign" -f -p 4 "$OUT/base.apk" "$OUT/aligned.apk"
KS="${KEYSTORE:-$OUT/../debug.keystore}"
if [ ! -f "$KS" ]; then
    keytool -genkeypair -keystore "$KS" -storepass android -keypass android -alias androiddebugkey \
        -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Zumiez Debug,O=JebetrexxMC,C=PH" >/dev/null
fi
"$BT/apksigner" sign --ks "$KS" --ks-pass pass:android --key-pass pass:android --out "$DIST/Zumiez.apk" "$OUT/aligned.apk"
"$BT/apksigner" verify "$DIST/Zumiez.apk"
ls -la "$DIST/Zumiez.apk"
