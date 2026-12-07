# Virtual COMAND — Native OpenXR Dial Lab

Quest passthrough and right-hand dial prototype built as a native Android APK with C++ and OpenXR. The C++ code is in [`src/`](src/), Android configuration and the minimal launcher are in [`android/`](android/), and [`build.sh`](build.sh) builds the APK. The project does not need the Unity editor or runtime.

## Build

```sh
bash build.sh
adb install -r Builds/VirtualCOMAND-Native-debug.apk
```

The build downloads a pinned revision of Meta's [OpenXR SDK](https://github.com/meta-quest/Meta-OpenXR-SDK) into `.sdk/`, copies the files from this repository into its passthrough sample, and writes `Builds/VirtualCOMAND-Native-debug.apk`. The SDK code remains subject to Meta's Oculus SDK License Agreement.

On this machine, the script defaults to Unity's bundled Android SDK, NDK, and JDK as generic build tools only. Set `ANDROID_HOME`, `ANDROID_NDK_HOME`, and `JAVA_HOME` to use another installation. Android platform 34 and build tools 36.0.0 are needed.

Open **Virtual COMAND Native** from Unknown Sources and put controllers down. The right hand is tracked and rendered from Meta's `XR_FB_hand_tracking_mesh`. Straighten and spread all five fingers, then hold steady for one second to place or replace the dial over the palm. Bent fingers cannot start placement. The five fingertips define its placement plane and size; other joints are used only to confirm finger straightness and read contact. Curl index and middle fingers near the dial, then move the hand across the placement plane to displace the dial along one of four fixed directions: left, right, forward, or back. A quick downward hand movement triggers a short press. Twisting the hand rotates the dial. The in-headset panel reports tracking, straight fingers, mesh, placement, displacement, press count, and rotation steps.

A head-facing dummy UI shows a 5-column, 3-row grid. Focus starts on its center cell. A tilt direction change moves focus one cell left, right, up, or down, stopping at the grid edge. Each dial rotation step moves focus to the next or previous cell in row-major order, wrapping at the ends. The dial's forward direction is set by the middle finger's proximal-to-tip axis when the dial is placed.

The dial is a 16 mm thick cylinder with a smoothly rounded edge and a lightweight procedural rough-metal shader. Hand geometry renders as a white rim. Live camera reflections were removed because they caused visible lag; the APK does not request headset camera access.

The current prototype uses an opaque dark XR background. Only fingertips whose tracked joint centers enter the dial's actual 16 mm thick volume are constrained. Each affected finger's **displayed** hand mesh moves along its own radial direction until its fingertip surface touches the dial's rounded outer edge; fingers outside the dial remain unchanged. Collision uses the fingertip radius reported by OpenXR. Gesture input continues to use the raw tracked joints. The debug panel shows how many fingers are visually snapped.
