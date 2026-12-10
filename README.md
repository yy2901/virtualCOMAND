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

A head-facing dummy UI shows a 5-column, 3-row grid. Focus starts on its center cell. When at least two fingertip spheres touch the dial, the distance-weighted angular movement of all continuously touching fingertips around the dial's vertical axis drives selection. Clockwise motion moves focus to the next cell and counterclockwise motion to the previous cell, wrapping at the ends. Each 18 degrees of tracked rotation is one step. Contact changes retain the input baseline when two or more fingertips remain in contact. Tilt navigation is temporarily disconnected while its gesture is being revised. The dial's forward direction is set by the middle finger's proximal-to-tip axis when the dial is placed.

## Clickwheel POC

The grid has **DIAL**, **CLICKWHEEL**, **TOUCHPAD**, and **META** tabs. Pinch the left thumb and index finger once to cycle tabs. The dial still uses the five-finger, one-second placement gesture. Clickwheel and Touchpad instead fit their interaction plane continuously from the right thumb, middle, ring, and little fingertips. The index fingertip is excluded from the fit and handles touch, motion, and tap. The middle finger sets the plane's forward direction. The visible flat controls use a larger 14 cm minimum diameter, while the original dial keeps its measured size.

In the Clickwheel tab, circle the right index fingertip clockwise or counterclockwise anywhere along the placed plane to cycle focus. The turning gesture uses the fingertip path itself, so it does not need to surround the rendered wheel. Each 30 degrees of path turning is one focus step. A short tap anywhere on the plane selects the focused cell when the finger lifts. The rendered wheel has no directional or center buttons.

In the Touchpad tab, slide the right index fingertip roughly left, right, up, or down anywhere along the placed plane. Each 20 mm of movement along the dominant direction moves focus by one grid cell, clamped at the grid edge. A short tap with less than 10 mm of motion selects the focused cell when the finger lifts. The debug panel shows contact, swipe steps, tap count, and focus.

The Clickwheel and Touchpad render as flat surfaces with no cylinder body. Their pose follows the four supporting fingertips, with smoothing. This approximates the local tangent of a curved surface where the fingers rest. Hand tracking alone cannot prove the fingers touch a physical surface or recover the surface away from the fingertips. No room scan, scene permission, or environment raycast is used. The debug panel reports `SURFACE FITTED` when the four fingertips are tracked.

The META tab uses Meta's `XR_META_hand_tracking_microgestures` extension when available. With the right hand, swipe the thumb along the side of the index finger left/right/forward/backward to move focus by one cell; thumb tap selects. Forward maps to grid up and backward to grid down. The tab needs no surface placement. The debug panel reports extension availability and the latest recognized gesture.

The dial is a 16 mm thick cylinder with a smoothly rounded edge and a lightweight procedural rough-metal shader. Hand geometry renders as a white rim. Live camera reflections were removed because they caused visible lag; the APK does not request headset camera access.

The prototype displays the Quest passthrough background. The demo grid is centered in the view, with the debug panel above it. The displayed hand mesh follows the raw tracked joints without fingertip snapping. Contact testing for the original dial uses the OpenXR fingertip joint radius against its 16 mm body, including its rounded edge. The debug panel shows the number of touching fingertips and the accumulated rotation degrees and steps.
