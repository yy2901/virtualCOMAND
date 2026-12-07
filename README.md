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

The grid has **DIAL**, **CLICKWHEEL**, and **TOUCHPAD** tabs. Pinch the left thumb and index finger once to cycle tabs. All modes use the same right-hand placement: spread all five right-hand fingers and hold for one second. The middle finger points toward the Clickwheel **UP** button and Touchpad's top edge. The flat controls use a larger 14 cm minimum diameter, while the original dial keeps its measured size.

In the Clickwheel tab, lower the right index fingertip onto **UP**, **DOWN**, **LEFT**, or **RIGHT** to move focus by one grid cell. Tap **OK** in the center to mark the focused cell as selected. Slide the index fingertip around the outer ring to step forward or backward through the cells; each 20 degrees of circular motion is one step. The debug panel shows wheel contact, the last tap, click count, and scroll events. Lift the finger before another directional or center tap.

In the Touchpad tab, touch the flat square with the right index fingertip and slide roughly left, right, up, or down. Each 20 mm of movement along the dominant direction moves focus by one grid cell, clamped at the grid edge. A short tap with less than 10 mm of motion selects the focused cell when the finger lifts. The debug panel shows contact, swipe steps, tap count, and focus.

### Surface placement

The Clickwheel uses the same five-finger, one-second hand placement. It renders as a flat surface with no cylinder body. If Quest Space Setup has captured a nearby horizontal surface, the app projects that hand placement onto the closest Scene plane large enough for the wheel, leaves 3 mm of clearance below the wheel, and projects the middle finger's direction onto the surface as **UP**. The plane must be within 35 cm of the hand placement. The debug panel reports `SURFACE FITTED` and the number of discovered planes. If no suitable plane or Scene permission is available, it reports `SURFACE PALM` and keeps the hand placement.

On the headset, grant the app's spatial data permission when prompted. A captured room from **Space Setup** is required for Scene planes. The prototype still uses the opaque XR background, so the physical surface is not shown; the `SURFACE` line is the current alignment diagnostic.

The dial is a 16 mm thick cylinder with a smoothly rounded edge and a lightweight procedural rough-metal shader. Hand geometry renders as a white rim. Live camera reflections were removed because they caused visible lag; the APK does not request headset camera access.

The current prototype uses an opaque dark XR background. The displayed hand mesh follows the raw tracked joints without fingertip snapping. Contact testing uses the OpenXR fingertip joint radius against the rendered dial's 16 mm body, including its rounded edge. The debug panel shows the number of touching fingertips and the accumulated rotation degrees and steps.
