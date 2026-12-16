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

Apple Music Library navigation (MusicKit) has four focus regions: the tab pills floating above the panel (Library / Web browser, centred), the full-width centre (a Back button above the cover flow), and along the bottom the section list (Playlists, Albums, Artists) on the left beside Now Playing. Every level (playlists, albums, artists, an artist's albums, and tracks) is a square 3D cover flow; only the focused cover has a highlight border, and the cover flow dims while another region has focus.

- **Pad and Wheel swipes** jump between regions: down from the centre goes to Now Playing, left from Now Playing to the sections, right from the sections to Now Playing, and up from either to the centre. Up from the cover flow selects Back when there is one, otherwise the tab bar. In Now Playing, horizontal swipes skip tracks; in the tab bar they choose a tab.
- **Pad single-finger movement** is a continuous D-pad inside regions and across their edges (left from the first cover reaches Back, down reaches Now Playing, up from the first section reaches the centre, right from the sections and left from a locked Now Playing cross between them). In unlocked Now Playing it seeks.
- **Wheel dial** moves linearly through tabs → Back → covers → sections → Now Playing; in Now Playing it seeks.
- **META** thumb swipes behave like the Pad D-pad; in Now Playing left/right choose Previous, Play/Pause or Next and never seek; left past Previous reaches the sections.
- A tap selects the focused item: a tab (Web opens the browser), a section, Back, a cover (opens it or plays the track) or, in Now Playing, play/pause (or the focused META button).
- **Dial, Wheel and Pad** reach Now Playing locked ("TAP TO CONTROL"): seeking and skipping are ignored and turning backward leaves it. The first tap (a press on Dial 5) only unlocks it; then turning or Pad movement seeks, horizontal swipes (Dial 5 slides) skip and tap (press) plays/pauses. Leaving Now Playing locks it again. META is not locked.

The Library panel is drawn by Android's hardware-accelerated Canvas into a `SurfaceTexture` that OpenXR samples directly as an external texture, with no per-frame pixel readback, JNI copy or texture upload. Cover flows use a real perspective Y-rotation. A software bitmap path remains only as a fallback before the surface is ready.

Artwork is lazy-loaded only for covers near the focus, with a 24 MB in-memory cache shared by URL, a 32 MB on-disk HTTP cache, de-duplicated in-flight requests and a one-minute back-off after a failed download. Library lists are cached in memory and in the app's private cache directory (up to seven days): a cached list is shown immediately and refreshed from the Apple Music API in the background only when it is older than 10 minutes, keeping the focused item. Signing in again clears the list cache. The disk HTTP cache is not used for Apple Music API requests.

Open **Virtual COMAND Native** from Unknown Sources. The original dial is preserved as the default mode. Put controllers down, straighten and spread all five right-hand fingers, then hold steady for one second to place it over the palm, floating with its bottom 8 mm above the fingertips (tracked fingertips resting on a desk read slightly above it). Bent fingers cannot start placement. The five fingertips define its placement plane once; its size is fixed. To place it again, press the RESET button on the left palm with the right index finger; the dial disappears until the next flat-hand placement. It behaves like a physical knob: turn, press and slide it with your fingers (see Dial 5 below).

A head-facing music panel has three upper sections (Playlists, Albums, Artists) with album-level Cover Flow and track lists. Now Playing spans the bottom row. The Library tab uses Apple's Android MusicKit SDK to sign in and the Apple Music API to load the user's playlists, albums, artists, and tracks; MediaPlayback streams selected library songs. Without a developer token, the offline prototype remains available: Marc Brauner's Sad But Ambitious EP, Kaikobad's Cascade EP, No_4mat's City Boy, and six more releases use the bundled `Xeno-Tone.mp3`. Spotify is not connected. The panel uses [Work Sans](https://github.com/weiweihuanghuang/Work-Sans) under the SIL Open Font License 1.1. The original dial's five-finger input is unchanged.

The panel has **Music** and **Web** tabs at the top. The Web tab is a browser at `https://labs.google/flow/tv/channels`, filling the panel below the tab pills. A VirtualDisplay renders the WebView (1920×1056, 1024 CSS px wide) straight into an OpenXR Android surface swapchain shown as a quad layer under the projection layer, which cuts a hole for it, so the compositor samples the page once at display resolution. If `XR_KHR_android_surface_swapchain` is unavailable it falls back to a GL-sampled SurfaceTexture. In the browser, moving up from the page always reaches the tab pills. META thumb swipes move to the nearest page element or tab pill in that direction and a tap activates it. Android WebView keeps its app data and DOM storage; the app flushes cookies on page load and pause. Selecting a web text field requests the Android system keyboard.

Focus changes play the short focus sound, except Wheel multi-finger swipes, which play their own swipe sound. Selecting a cell plays the separate click sound. All three clips are packaged under [`android/res/raw/`](android/res/raw/).

## Modes and selection

To open the mode menu, face the **left palm toward the headset and pinch the left thumb and index finger**. Pinch again within one second to advance one mode; release before each pinch. The highlighted tile shows the current mode. The menu hides after one second without a new pinch, or immediately when the left palm turns away. The four modes are Dial 5, Wheel, Pad, and Meta D-pad. No controller input or right-hand menu selection is used.

**Wheel** and **Pad** start attached to the tracked left palm plane (40% larger than the measured palm center, 5 mm along its normal; Wheel is circular and Pad is square). A small handle sits on the far (finger-side) edge of the palm surface. Pinch it with the right thumb and index finger and drag to detach the surface into space. A detached surface uses three thin, tall box handles. Pinch the near-edge **master** handle to move and rotate the whole rig using the right palm orientation; the size and slave handles follow it. Pinch the smaller far-edge **size** handle to set the second surface point and so the size; the **slave** handle follows it. The master and size points always sit on opposite edges of the operation surface: their midpoint is the surface center and half their separation is its size. Pinch the side slave handle to place the third point and set the plane normal. While a surface is detached, a **RESET** button appears on the left palm; touching it with the right index finger returns the surface to the palm. Wheel and Pad detach and reset independently.

**Dial 5** (the five-finger dial) is a simulated physical knob, like a car's rotary controller, fixed where it was placed. Spheres on every right-hand joint and bone collide with the dial body ([`src/DialPhysics.h`](src/DialPhysics.h)). It has one rotational degree of freedom and never tilts:
- **Turn**: touching fingers drag it by friction. Their motion is fitted to a turn about the axis plus a spring-resisted slide, so tangential motion turns and radial motion slides. It has 18-degree detents; each click moves one Library item (seeks in Now Playing). The first click comes about 10 degrees from rest, and the dial snaps into its detent when released.
- **Press**: only fingers that came straight down onto the flat cap push it down along its axis (fingers sliding in over the rim, from the side or from below never press) (10 mm travel); at 6.5 mm it clicks once to select or play/pause (and unlock Now Playing). The deep threshold absorbs Quest 3 fingertip depth jitter, and fingers curled over the bevel to grip it never press.
- **Slide**: grip it and push it left, right, forward or back on a "+" gate (14 mm travel); at 10 mm it switches regions like a Wheel swipe (left/right skips tracks in Now Playing). One slide per contact: until every finger lifts, the dial stays on the half-axis it slid along, so pulling the hand back past center does not bounce into the opposite direction. It springs back when released.
- A turn of 6 degrees or more disables press and slide until every finger lifts; a press or slide freezes turning until it springs back.
- A rendered hand pressing from above stops on the cap: the whole hand mesh is lifted, never bent. Fingers gripping the rim from the side are not constrained. After placement or lost tracking, collisions start only once the hand has fully left the dial. The real passthrough hand cannot be altered; the opaque dial covers it.

In the Clickwheel tab, circle the right index fingertip clockwise or counterclockwise inside the visible circular surface to move through Library items. Multi-finger swipes switch Library sections. In Now Playing, circling seeks, left/right multi-finger swipes skip tracks, and a single-finger tap plays or pauses. In the Web browser tab, the wheel follows web element tab order, swipes choose the nearest element in the requested direction, and tap activates it.

In the Touchpad tab, both a multi-finger swipe and each single-finger movement step act as directional-pad input. In Now Playing, single-finger movement seeks, horizontal multi-finger swipes skip tracks, and a tap plays or pauses. In the Apple Music tab, both gestures move focus geometrically among visible web controls.

The Clickwheel and Touchpad remain flat. Their surface comes from the three-point Handle placement or the live left palm plane. The debug panel reports tracking, contact, movement and resize state.

The META tab uses Meta's `XR_META_hand_tracking_microgestures` extension when available. With the right hand, swipe the thumb along the side of the index finger left/right/forward/backward to move focus by one cell; thumb tap selects. Forward maps to grid up and backward to grid down. The tab needs no surface placement. The debug panel reports extension availability and the latest recognized gesture.

The dial is a 16 mm thick cylinder with a smoothly rounded edge, a fixed 7 cm in diameter, with a white satin procedural shader: fine concentric brushing on the cap and a knurled grip on the edge. Hand geometry renders as a white rim. Live camera reflections were removed because they caused visible lag; the APK does not request headset camera access.

The prototype displays the Quest passthrough background. The panel is 3DoF-fixed: it follows head position but keeps the orientation of the local reference space, so recentering (hold the Meta button) brings it back in front. The tracked right-hand mesh is drawn as a shaded white hand over the panel and web page. The debug status panel, the 15-cell demo grid and the built-in demo music library are not rendered by default; re-enable them with `kShowDebugPanel` / `kShowDemoGrid` in `src/XrPassthroughGl.h` and `SHOW_DEMO_LIBRARY` in `MusicPanelRenderer.java`. Outside Dial 5 the displayed hand mesh follows the raw tracked joints. Dial collision uses the OpenXR joint radii against its 16 mm body, including its rounded edge. The debug panel shows contacts, whether collision is live, rotation, press depth, slide distance and event counts.
