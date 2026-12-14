# Virtual COMAND — Native OpenXR Dial Lab

Quest passthrough and right-hand dial prototype built as a native Android APK with C++ and OpenXR. The C++ code is in [`src/`](src/), Android configuration and the minimal launcher are in [`android/`](android/), and [`build.sh`](build.sh) builds the APK. The project does not need the Unity editor or runtime.

## Build

```sh
bash build.sh
adb install -r Builds/VirtualCOMAND-Native-debug.apk
```

The build downloads a pinned revision of Meta's [OpenXR SDK](https://github.com/meta-quest/Meta-OpenXR-SDK) into `.sdk/`, copies the files from this repository into its passthrough sample, and writes `Builds/VirtualCOMAND-Native-debug.apk`. The SDK code remains subject to Meta's Oculus SDK License Agreement.

On this machine, the script defaults to Unity's bundled Android SDK, NDK, and JDK as generic build tools only. Set `ANDROID_HOME`, `ANDROID_NDK_HOME`, and `JAVA_HOME` to use another installation. Android platform 34 and build tools 36.0.0 are needed.

Open **Virtual COMAND Native** from Unknown Sources. The original dial is preserved as the default mode. Put controllers down, straighten and spread all five right-hand fingers, then hold steady for one second to place or replace it over the palm. Bent fingers cannot start placement. The five fingertips define its placement plane and size. Its original multi-finger rotation and hand movement behavior remains available.

A head-facing music panel now shows an offline library prototype with four destinations: Home, Marc Brauner, Kaikobad, and Now Playing. Home and artist destinations have an animated album Cover Flow; opening an album shows a track list, and selecting a track opens Now Playing. Previous, play/pause, and next are interactive mock controls with no audio. Album titles and track lists come from the artists' public Bandcamp pages; cover art is procedurally drawn and does not copy the released artwork. Apple Music login, catalog loading, and actual playback require an Apple Developer Media ID, Media Services key, and the official Android MusicKit SDK, followed by Quest compatibility testing. The panel uses [Work Sans](https://github.com/weiweihuanghuang/Work-Sans) under the SIL Open Font License 1.1; the font and license are packaged under `android/assets/fonts/`. When at least two fingertip spheres touch the original dial, the distance-weighted angular movement of all continuously touching fingertips around the dial's vertical axis drives selection. Clockwise motion moves focus to the next cell and counterclockwise motion to the previous cell, wrapping at the ends. Each 18 degrees of tracked rotation is one step. Contact changes retain the input baseline when two or more fingertips remain in contact. Tilt navigation is temporarily disconnected while its gesture is being revised. The dial's forward direction is set by the middle finger's proximal-to-tip axis when the dial is placed.

Focus changes play the short focus sound, except Wheel multi-finger swipes, which play their own swipe sound. Selecting a cell plays the separate click sound. All three clips are packaged under [`android/res/raw/`](android/res/raw/).

## Modes and selection

To open the mode menu, face the **left palm toward the headset and pinch the left thumb and index finger**. Pinch again within one second to advance one mode; release before each pinch. The highlighted tile shows the current mode. The menu hides after one second without a new pinch, or immediately when the left palm turns away. The eight modes are Original Dial, Dial Handle, Dial Left Palm, Wheel Handle, Wheel Left Palm, Pad Handle, Pad Left Palm, and Meta D-pad. No controller input or right-hand menu selection is used. The left palm modes require the left palm joints to be tracked.

The three **Handle** modes start in front of the headset and use three thin, tall box handles. Each box starts at its surface contact point, aligned to the tracked index fingertip rather than offset by the joint radius. Pinch the near-edge **master** handle with the right thumb and index finger to move and rotate the whole rig using the right palm orientation; the size and slave handles follow it. Pinch the smaller far-edge **size** handle to place the second surface point; the **slave** handle follows the size handle. The master and size points always sit on opposite edges of the operation surface: their midpoint is the surface center and half their separation is its size. Pinch the side slave handle to place the third point and set the plane normal. The handle positions persist after release. Moving master keeps the surface and both children with it. Each Handle mode remembers its own size and fitted pose. The **Left Palm** modes follow the tracked left palm plane. Left Palm Wheel and Pad are 40% larger than the measured palm center and sit 5 mm farther along its normal; Left Palm Dial keeps the original palm size. Wheel is circular and Pad is square.

The two new dial variants are thin DJ-style knobs. Only the right thumb and index fingertip contact the knob. Their line angle drives rotation in 15-degree focus steps, while their midpoint displacement selects one of four tilt directions. A quick downward movement selects the focused grid cell. The original dial remains the separate five-finger variant.

In the Clickwheel tab, circle the right index fingertip clockwise or counterclockwise inside the visible circular surface to move focus within the current destination. Rotation is measured around the wheel center; motion near the center and sudden tracking jumps are ignored. Each 30 degrees of rotation with at least 18 mm of fingertip travel moves focus one item, with at most one item per update. Swipe two or more of the right index, middle, ring, and little fingertips together across the circle to switch destination left, right, up, or down. A short single-finger tap inside the circle opens an album, selects a track, or activates a playback mock control. Leaving the circle cancels the gesture without a tap. The rendered wheel has no directional or center buttons.

In the Touchpad tab, slide the right index fingertip inside the visible square to move focus within the current destination. Each 20 mm of movement along the dominant direction moves focus one item. Two or more fingertips swiped together switch destination. A short tap with less than 12 mm of motion activates the focused item when the finger lifts or rebounds from a press. Leaving the square cancels the gesture without a tap. The debug panel shows contact, swipe steps, tap count, and focus.

The Clickwheel and Touchpad remain flat. Their surface comes from the three-point Handle placement or the live left palm plane. The debug panel reports tracking, contact, movement and resize state.

The META tab uses Meta's `XR_META_hand_tracking_microgestures` extension when available. With the right hand, swipe the thumb along the side of the index finger left/right/forward/backward to move focus by one cell; thumb tap selects. Forward maps to grid up and backward to grid down. The tab needs no surface placement. The debug panel reports extension availability and the latest recognized gesture.

The dial is a 16 mm thick cylinder with a smoothly rounded edge and a lightweight procedural rough-metal shader. Hand geometry renders as a white rim. Live camera reflections were removed because they caused visible lag; the APK does not request headset camera access.

The prototype displays the Quest passthrough background. The demo grid is centered in the view, with the debug panel above it. The displayed hand mesh follows the raw tracked joints without fingertip snapping. Contact testing for the original dial uses the OpenXR fingertip joint radius against its 16 mm body, including its rounded edge. The debug panel shows the number of touching fingertips and the accumulated rotation degrees and steps.
