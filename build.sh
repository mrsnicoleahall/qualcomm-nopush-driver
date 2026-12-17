#!/bin/bash
# Builds vulkan.adreno-nopush.so and packs it with meta.json, the way Eden's GPU driver manager installs drivers.
# Needs the Android NDK (r27 used): ANDROID_NDK_HOME=/path/to/android-ndk ./build.sh
# On Linux, set HOST=linux-x86_64.
set -e
cd "$(dirname "$0")"
: "${ANDROID_NDK_HOME:?set ANDROID_NDK_HOME to your Android NDK}"
B=$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/${HOST:-darwin-x86_64}/bin
$B/aarch64-linux-android29-clang -shared -fPIC -O2 -Wall -Wextra -Werror -fvisibility=hidden \
  -Wl,-soname,vulkan.adreno-nopush.so -Wl,-z,max-page-size=16384 -o vulkan.adreno-nopush.so shim.c -llog -ldl
$B/llvm-strip --strip-unneeded vulkan.adreno-nopush.so
$B/aarch64-linux-android29-clang -O1 -Wall -o nopush-check check.c
rm -f qualcomm-nopush-driver.zip
zip -q -X qualcomm-nopush-driver.zip meta.json vulkan.adreno-nopush.so
echo "built qualcomm-nopush-driver.zip and nopush-check"
