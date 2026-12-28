#!/bin/bash
# Builds a tiny app around src/Vault.cpp, installs it in the running emulator and shows what it says
set -e
cd "$(dirname "$0")/../.."; sdk=$ANDROID_HOME; tools=$(ls -d "$sdk"/build-tools/* | sort -V | tail -1); jar=$(ls -d "$sdk"/platforms/android-3[2-6]/android.jar | sort -V | tail -1)
ndk=$(ls -d "$sdk"/ndk/* | sort -V | tail -1); w=$(mktemp -d); mkdir -p "$w/lib/x86_64" "$w/classes"
"$ndk"/toolchains/llvm/prebuilt/linux-x86_64/bin/x86_64-linux-android24-clang++ -std=c++20 -shared -fPIC -static-libstdc++ -Itest/stub -Iinclude test/vault/test.cpp src/Vault.cpp -llog -o "$w/lib/x86_64/libvaulttest.so"
javac -source 8 -target 8 -Xlint:-options -cp "$jar" -d "$w/classes" test/vault/Main.java
"$tools/d8" --lib "$jar" --output "$w" "$w"/classes/com/beatgames/beatsaber/*.class
"$tools/aapt2" link -o "$w/a.apk" -I "$jar" --manifest test/vault/AndroidManifest.xml
(cd "$w" && zip -qr a.apk classes.dex lib); "$tools/zipalign" -f 4 "$w/a.apk" "$w/b.apk"
keytool -genkeypair -keystore "$w/k" -storepass password -alias a -keyalg RSA -dname CN=test >/dev/null 2>&1
"$tools/apksigner" sign --ks "$w/k" --ks-pass pass:password "$w/b.apk"
adb install -r "$w/b.apk"; adb logcat -c; adb shell am start -W -n com.beatgames.beatsaber/.Main
for i in $(seq 30); do sleep 1; adb logcat -d -s VaultTest:I > "$w/log"; grep -q "done," "$w/log" && break; done
cat "$w/log"; grep -q "done, 0 wrong" "$w/log" || { adb logcat -d | tail -60; exit 1; }
