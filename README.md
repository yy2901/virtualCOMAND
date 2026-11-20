# Virtual COMAND — Dial Input Lab

Unity 6000.6.10f1 / Quest 3 / OpenXR / XR Hands. This first milestone contains only the imaginary dial gesture prototype and an in-headset debug panel.

## Run on Quest 3

1. Enable Developer Mode for the headset in the Meta Horizon mobile app. Connect Quest 3 by USB and accept the USB debugging prompt inside the headset.
2. Open this folder in Unity Hub with Unity **6000.6.10f1**. Install that Editor's **Android Build Support**, **Android SDK & NDK Tools**, and **OpenJDK** modules if needed.
3. Open `Assets/Scenes/DialInputLab.unity`. In **File > Build Profiles**, select **Android (Meta Quest)** or Android and switch the active platform.
4. Use **Build And Run**. Alternatively, use the command below from the project root to make a development APK:

```sh
'/Applications/Unity/Hub/Editor/6000.6.10f1/Unity.app/Contents/MacOS/Unity' \
  -batchmode -nographics -quit -projectPath "$PWD" -buildTarget Android \
  -executeMethod QuestBuild.Build -logFile /private/tmp/virtual-comand-build.log
```

Install a built APK with Unity's bundled ADB:

```sh
'/Applications/Unity/Hub/Editor/6000.6.10f1/PlaybackEngines/AndroidPlayer/SDK/platform-tools/adb' devices -l
'/Applications/Unity/Hub/Editor/6000.6.10f1/PlaybackEngines/AndroidPlayer/SDK/platform-tools/adb' install -r Builds/VirtualCOMAND.apk
```

The app appears under **Unknown Sources** in the Quest library. Put controllers down so Quest switches to hand tracking.

## Prototype interaction

The saved scene `Assets/Scenes/DialInputLab.unity` is the source of truth. On Quest, the right-hand dial follows the palm; curl the index and middle fingers to touch it. While holding, twist for rotation, move sideways for tilt, and push down for press. The centered panel reports tracking and gesture state. Both hands show tracked joints and connecting bones.

Runtime code lives in `Assets/Scripts/`: `VirtualDialInput.cs` recognizes gestures, `HandJointsVisual.cs` draws the hand joints, and `DialDebugPanel.cs` updates the panel. `Assets/Editor/QuestBuild.cs` builds the checked-in scene. `Assets/Editor/QuestOpenXRLoaderBuildFix.cs` excludes Unity's test-only Mock Runtime loader from Quest APKs.

Gesture thresholds are editable on the **Dial Input Engine** component in the scene.
