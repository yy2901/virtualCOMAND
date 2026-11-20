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
  -executeMethod VirtualComandSetup.BuildAndroid -logFile /private/tmp/virtual-comand-build.log
```

Install a built APK with Unity's bundled ADB:

```sh
'/Applications/Unity/Hub/Editor/6000.6.10f1/PlaybackEngines/AndroidPlayer/SDK/platform-tools/adb' devices -l
'/Applications/Unity/Hub/Editor/6000.6.10f1/PlaybackEngines/AndroidPlayer/SDK/platform-tools/adb' install -r Builds/VirtualCOMAND.apk
```

The app appears under **Unknown Sources** in the Quest library. Put controllers down so Quest switches to hand tracking.

## Prototype interaction

Use the **right hand**. A hand palm inside the visible dial's radius counts as **touching**. Once touching, twist the hand around the dial's vertical axis for rotation, shift the hand horizontally for a four-way tilt, and push down about 4.5 cm for a press. The panel shows tracking, touch, press, tilt, rotation angle, and cumulative rotary steps. The ring changes color on touch and press.

Thresholds are editable on the **Dial Input Engine** component in the scene. The dial is placed once relative to headset position at startup, then stays in the world. This is an initial gesture heuristic for on-device tuning, not a validated recognition model. Reopen the app to reposition the dial.

The input code is in `Assets/Scripts/VirtualDialInput.cs`; the panel is in `Assets/Scripts/DialDebugPanel.cs`; the scene and XR setup generator is `Assets/Editor/VirtualComandSetup.cs` (menu **Virtual COMAND > Create Dial Input Lab**).
