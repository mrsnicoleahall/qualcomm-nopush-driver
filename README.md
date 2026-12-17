# Qualcomm system driver, no push descriptors

A GPU driver package for Eden-based Switch emulators on Android (Eden, Eden Duo). It runs your device's own Qualcomm driver and hides one Vulkan feature, `VK_KHR_push_descriptor`. That stops a crash that comes after a few minutes of play on Qualcomm's driver.

Use it for a game that crashes on the system driver but can't use Turnip, for example because Turnip garbles its text.

## The crash it fixes

The game closes after some minutes of normal play, at a random place. The crash log shows `SIGSEGV` in `Core::Timing::CoreTiming::UnscheduleEvent` or `CoreTiming::Advance`, and sometimes in `free()` inside `vulkan.adreno.so`.

The cause was found by k1r4ct in [eden-emu pull request 4733](https://git.eden-emu.dev/eden-emu/eden/pulls/4733): Qualcomm's driver frees memory of its own while it handles `vkCmdPushDescriptorSetWithTemplate` and writes into it later, which damages whatever reuses that memory. The emulator itself is fine. With push descriptors gone, Eden uses plain descriptor sets and the damage stops. That pull request makes the same change inside Eden. This package gives you the same result today, with no new emulator build.

## What was tested

- **Device:** AYN Thor Max (Snapdragon 8 Gen 2, Adreno 740), Android 13, Qualcomm driver 512.676.53
- **Emulator:** Eden Duo 1.4.2
- **Game:** DRAGON QUEST BUILDERS. On the system driver it crashed after about 9 and 11 minutes of play. With this package: more than 30 minutes of play without a crash. The text stays clean, as on the system driver. On every Turnip driver it is garbled.
- **Checked:** `nopush-check` (below) on the device: the same driver and driver version, 108 of 109 device extensions, only `VK_KHR_push_descriptor` hidden.

Only one device and one driver version have been tried. Reports from other devices are welcome in the issues.

## Install

1. Download `qualcomm-nopush-driver.zip` from [Releases](../../releases). Don't unzip it.
2. In Eden or Eden Duo, open the GPU driver manager and install the zip.
3. Pick it for the game that crashes: hold the game, open its custom settings, and choose it as the GPU driver. You can also pick it for every game.

To check it's active, the log still says `Report: Driver: Qualcomm Technologies Inc. Adreno Vulkan Driver …`, and `adb logcat -s adreno-nopush` shows `1 hidden`.

To go back, pick the system driver again. Once your emulator includes pull request 4733, you don't need this package anymore, but it does no harm.

## How it works

Eden loads a custom driver through libadrenotools. This package is a small Android Vulkan driver module (`HMI`, about 7 KB). It loads the real `vulkan.adreno.so` from the vendor partition, the same way Android does, and passes everything to it. It only changes `vkEnumerateDeviceExtensionProperties`, which leaves out `VK_KHR_push_descriptor`. All the code is in [`shim.c`](shim.c).

## Limits

- It loads `vulkan.adreno.so`, the usual name on Snapdragon devices. It won't work where the driver has another name.
- 64-bit (arm64) only, Android 9 or newer.
- The speed cost of plain descriptor sets wasn't measured. The tested game played normally.

## Build it yourself

```bash
ANDROID_NDK_HOME=/path/to/android-ndk ./build.sh
```

This makes `qualcomm-nopush-driver.zip` and the test tool `nopush-check`. To test on a device:

```bash
adb push vulkan.adreno-nopush.so nopush-check /data/local/tmp/
adb shell "cd /data/local/tmp && chmod 755 nopush-check && ./nopush-check ./vulkan.adreno-nopush.so"
```

It prints both drivers and ends with `OK` when only push descriptors are hidden.

## Credits

The diagnosis is k1r4ct's ([eden-emu pull request 4733](https://git.eden-emu.dev/eden-emu/eden/pulls/4733)). Custom driver loading is [libadrenotools](https://github.com/bylaws/libadrenotools).

MIT License.
