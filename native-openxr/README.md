# Virtual COMAND Native OpenXR

This is a Quest Android APK built with C++ and OpenXR, without the Unity editor or runtime. Kotlin is unnecessary for this prototype: Meta's sample supplies a minimal Java `NativeActivity` launcher, while passthrough, right-hand joint tracking, gesture detection, and rendering run in C++.

The C++ source, Android manifest, and build configuration are checked into [`overlay/`](overlay/). The build script copies these files over a pinned revision of Meta's [OpenXR SDK](https://github.com/meta-quest/Meta-OpenXR-SDK) and builds its native passthrough sample as `com.virtualcomand.nativeopenxr`. The SDK code remains subject to Meta's Oculus SDK License Agreement.

## Build

```sh
bash native-openxr/build.sh
```

Run from the repository root. The script downloads the pinned Meta SDK on first use, uses the installed Android SDK/NDK and JDK, and writes `Builds/VirtualCOMAND-Native-debug.apk`. On this machine, it defaults to Unity's bundled Android SDK, NDK, and JDK **as build tools only**. Set `ANDROID_HOME`, `ANDROID_NDK_HOME`, and `JAVA_HOME` to use independent Android Studio installations instead. The build needs Android platform 34 and build tools 36.0.0.

Install with:

```sh
adb install -r Builds/VirtualCOMAND-Native-debug.apk
```

Open **Virtual COMAND Native** from Unknown Sources. Put controllers down so Quest switches to hand tracking. The tracked right hand is drawn as a translucent mesh supplied by `XR_FB_hand_tracking_mesh`; the mesh is skinned to the same OpenXR joint poses used for input. Spread the five right-hand fingertips into a flat plane and hold them steady for one second to place or replace the dial. The placement plane and dial center are fitted from the five fingertip positions; palm and knuckle joints are used only for later contact input. Curl the index and middle fingers near the dial; move across it to tilt, press inward to depress it, and twist to rotate. The dial is a translucent cylinder.

An in-headset panel reports hand tracking, mesh visibility, valid fingertip count, plane error, hold progress, placement, touch, press, tilt, and rotation steps. If the runtime lacks the mesh extension, the dial input remains available and the panel reports `MESH UNAVAILABLE`. The Meta sample floor plane and tracking axes have been removed.

The APK is built from the files in this repository. Passthrough, hand gestures, and visual positioning still require a headset test. If the app exits immediately, capture `adb logcat -s XrPassthrough:*` for the OpenXR error.
