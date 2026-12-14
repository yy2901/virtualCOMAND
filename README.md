# Virtual COMAND — Native OpenXR Dial Lab

Quest passthrough and right-hand dial prototype built as a native Android APK with C++ and OpenXR. The C++ code is in [`src/`](src/), Android configuration and the minimal launcher are in [`android/`](android/), and [`build.sh`](build.sh) builds the APK. The project does not need the Unity editor or runtime.

## Build

```sh
bash build.sh
adb install -r Builds/VirtualCOMAND-Native-debug.apk
```

The build downloads a pinned revision of Meta's [OpenXR SDK](https://github.com/meta-quest/Meta-OpenXR-SDK) into `.sdk/`, copies the files from this repository into its passthrough sample, and writes `Builds/VirtualCOMAND-Native-debug.apk`. The SDK code remains subject to Meta's Oculus SDK License Agreement.

On this machine, the script defaults to Unity's bundled Android SDK, NDK, and JDK as generic build tools only. Set `ANDROID_HOME`, `ANDROID_NDK_HOME`, and `JAVA_HOME` to use another installation. Android platform 34 and build tools 36.0.0 are needed.

### Apple Music setup

Download Apple's **Android MusicKit SDK** from [Apple Developer Downloads](https://developer.apple.com/download/all/?q=Android+MusicKit). Copy `MusicKitAuth-release-1.1.5.aar` and `MediaPlayback-release-1.1.4.aar` to `android/libs/`. The AARs are ignored by Git. Generate a 30-day developer token locally with:

```sh
node tools/generate_apple_music_token.mjs /path/to/AuthKey.p8 TEAM_ID KEY_ID android/assets/music_config.json
```

The `.p8` key stays outside the project. `music_config.json` is ignored by Git but bundled into local APK builds; regenerate it before expiry. A production build should fetch a short-lived developer token from a server. Apple Music for Android must also be installed on Quest for the official SDK's authentication handoff. The app APK is available from [Apple's CDN](https://apps.mzstatic.com/content/android-apple-music-apk/applemusic.apk); verify its Apple Inc signing certificate before installing. The headset needs an Apple Music subscription for full playback.

The MusicKit login callback (`SDKUriHandlerActivity`) uses the SDK's AppCompat-based `MusicKitAuthTheme`, separately from the OpenXR launcher's fullscreen theme. Without this theme, the sign-in callback can terminate the app with a `Theme.AppCompat` exception.

Before creating the playback controller, the app explicitly loads `c++_shared` and `appleMusicSDK`, as required by Apple's sample, and supplies its main-thread callback handler. Bundling the native libraries alone does not initialize MusicKit playback.

Selecting a song queues every song in the open album or playlist, starting at the selected one, so previous/next work. Now Playing shows the current track's artwork and Previous, Play/Pause and Next buttons.

**The Apple Music browser tab is temporarily disabled** (greyed out and not focusable; no WebView is created). Re-enable it with `AppleMusicSdk.BROWSER_ENABLED` and `kLastPanelTab` in `src/XrPassthrough.cpp`.

Apple Music Library navigation (MusicKit) has four focus regions: the tab bar (Library / Apple Music browser), the section list on the left (Playlists, Albums, Artists), the centre (a Back button above the cover flow) and Now Playing at the bottom. Every level (playlists, albums, artists, an artist's albums, and tracks) is a square 3D cover flow; only the focused cover has a highlight border, and the cover flow dims while another region has focus.

- **Pad and Wheel swipes** jump between regions: left from the centre goes to the sections, right from the sections to the centre, down to Now Playing and up from Now Playing to the centre. Up from the cover flow selects Back when there is one, otherwise the tab bar. In Now Playing, horizontal swipes skip tracks; in the tab bar they choose a tab.
- **Pad single-finger movement** is a continuous D-pad inside regions and across their edges (left from the first cover reaches the sections, up/down through the sections reaches the tabs or Now Playing, right opens the focused section). In Now Playing it seeks.
- **Wheel dial** moves linearly through tabs → sections → Back → covers → Now Playing; in Now Playing it seeks.
- **META** thumb swipes behave like the Pad D-pad; in Now Playing left/right choose Previous, Play/Pause or Next and never seek.
- A tap selects the focused item: a tab (Apple Music opens the browser), a section, Back, a cover (opens it or plays the track) or, in Now Playing, play/pause (or the focused META button).

The Library panel is drawn by Android's hardware-accelerated Canvas into a `SurfaceTexture` that OpenXR samples directly as an external texture, like the Apple Music browser tab: there is no per-frame pixel readback, JNI copy or texture upload. Cover flows use a real perspective Y-rotation. A software bitmap path remains only as a fallback before the surface is ready.

Artwork is lazy-loaded only for covers near the focus, with a 24 MB in-memory cache shared by URL, a 32 MB on-disk HTTP cache, de-duplicated in-flight requests and a one-minute back-off after a failed download. Library lists are cached in memory and in the app's private cache directory (up to seven days): a cached list is shown immediately and refreshed from the Apple Music API in the background only when it is older than 10 minutes, keeping the focused item. Signing in again clears the list cache. The disk HTTP cache is not used for Apple Music API requests.

Open **Virtual COMAND Native** from Unknown Sources. The original dial is preserved as the default mode. Put controllers down, straighten and spread all five right-hand fingers, then hold steady for one second to place or replace it over the palm. Bent fingers cannot start placement. The five fingertips define its placement plane and size. Its original multi-finger rotation and hand movement behavior remains available.

A head-facing music panel has three upper sections (Playlists, Albums, Artists) with album-level Cover Flow and track lists. Now Playing spans the bottom row. The Library tab uses Apple's Android MusicKit SDK to sign in and the Apple Music API to load the user's playlists, albums, artists, and tracks; MediaPlayback streams selected library songs. Without a developer token, the offline prototype remains available: Marc Brauner's Sad But Ambitious EP, Kaikobad's Cascade EP, No_4mat's City Boy, and six more releases use the bundled `Xeno-Tone.mp3`. Spotify is not connected. The panel uses [Work Sans](https://github.com/weiweihuanghuang/Work-Sans) under the SIL Open Font License 1.1. The original dial's five-finger input is unchanged.

The panel has **Library** and **Apple Music** tabs at the top. The Apple Music tab remains a browser at `https://music.apple.com/`, rendered through a VirtualDisplay-backed SurfaceTexture and sampled directly by OpenXR without per-frame bitmap readback. Android WebView keeps its app data and DOM storage; the app flushes cookies on page load and pause. Selecting a web text field requests the Android system keyboard.

Focus changes play the short focus sound, except Wheel multi-finger swipes, which play their own swipe sound. Selecting a cell plays the separate click sound. All three clips are packaged under [`android/res/raw/`](android/res/raw/).

## Modes and selection

To open the mode menu, face the **left palm toward the headset and pinch the left thumb and index finger**. Pinch again within one second to advance one mode; release before each pinch. The highlighted tile shows the current mode. The menu hides after one second without a new pinch, or immediately when the left palm turns away. The eight modes are Original Dial, Dial Handle, Dial Left Palm, Wheel Handle, Wheel Left Palm, Pad Handle, Pad Left Palm, and Meta D-pad. No controller input or right-hand menu selection is used. The left palm modes require the left palm joints to be tracked.

The three **Handle** modes start in front of the headset and use three thin, tall box handles. Each box starts at its surface contact point, aligned to the tracked index fingertip rather than offset by the joint radius. Pinch the near-edge **master** handle with the right thumb and index finger to move and rotate the whole rig using the right palm orientation; the size and slave handles follow it. Pinch the smaller far-edge **size** handle to place the second surface point; the **slave** handle follows the size handle. The master and size points always sit on opposite edges of the operation surface: their midpoint is the surface center and half their separation is its size. Pinch the side slave handle to place the third point and set the plane normal. The handle positions persist after release. Moving master keeps the surface and both children with it. Each Handle mode remembers its own size and fitted pose. The **Left Palm** modes follow the tracked left palm plane. Left Palm Wheel and Pad are 40% larger than the measured palm center and sit 5 mm farther along its normal; Left Palm Dial keeps the original palm size. Wheel is circular and Pad is square.

The two new dial variants are thin DJ-style knobs. Only the right thumb and index fingertip contact the knob. Their line angle drives rotation in 15-degree focus steps, while their midpoint displacement selects one of four tilt directions. A quick downward movement selects the focused grid cell. The original dial remains the separate five-finger variant.

In the Clickwheel tab, circle the right index fingertip clockwise or counterclockwise inside the visible circular surface to move through Library items. Multi-finger swipes switch Library sections. In Now Playing, circling seeks, left/right multi-finger swipes skip tracks, and a single-finger tap plays or pauses. In the Apple Music browser tab, the wheel follows web element tab order, swipes choose the nearest element in the requested direction, and tap activates it.

In the Touchpad tab, both a multi-finger swipe and each single-finger movement step act as directional-pad input. In Now Playing, single-finger movement seeks, horizontal multi-finger swipes skip tracks, and a tap plays or pauses. In the Apple Music tab, both gestures move focus geometrically among visible web controls.

The Clickwheel and Touchpad remain flat. Their surface comes from the three-point Handle placement or the live left palm plane. The debug panel reports tracking, contact, movement and resize state.

The META tab uses Meta's `XR_META_hand_tracking_microgestures` extension when available. With the right hand, swipe the thumb along the side of the index finger left/right/forward/backward to move focus by one cell; thumb tap selects. Forward maps to grid up and backward to grid down. The tab needs no surface placement. The debug panel reports extension availability and the latest recognized gesture.

The dial is a 16 mm thick cylinder with a smoothly rounded edge and a lightweight procedural rough-metal shader. Hand geometry renders as a white rim. Live camera reflections were removed because they caused visible lag; the APK does not request headset camera access.

The prototype displays the Quest passthrough background. The demo grid is centered in the view, with the debug panel above it. The displayed hand mesh follows the raw tracked joints without fingertip snapping. Contact testing for the original dial uses the OpenXR fingertip joint radius against its 16 mm body, including its rounded edge. The debug panel shows the number of touching fingertips and the accumulated rotation degrees and steps.
