#!/usr/bin/env bash
set -euo pipefail

repo_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
sdk_dir="${META_OPENXR_SDK_DIR:-$repo_dir/.sdk}"
sdk_sha="bbed2f20e38a5df7113630771c83cb8279e4fc26"
sdk_url="https://github.com/meta-quest/Meta-OpenXR-SDK.git"

if [[ ! -d "$sdk_dir/.git" ]]; then
  mkdir -p "$sdk_dir"
  git -C "$sdk_dir" init -q
  git -C "$sdk_dir" remote add origin "$sdk_url"
  git -C "$sdk_dir" fetch --depth 1 origin "$sdk_sha"
  git -C "$sdk_dir" checkout --detach -q FETCH_HEAD
fi

if [[ "$(git -C "$sdk_dir" rev-parse HEAD)" != "$sdk_sha" ]]; then
  echo "Meta SDK checkout has the wrong revision: $sdk_dir" >&2
  exit 1
fi

sample_dir="$sdk_dir/Samples/XrSamples/XrPassthrough"
rm -f "$sample_dir/Src/SceneSurface.cpp" "$sample_dir/Src/SceneSurface.h"
rm -f "$sample_dir/Src/ClickwheelMath.h"
rm -f "$sample_dir/Src/FingertipSurface.h" "$sample_dir/Src/DepthSurface.cpp" "$sample_dir/Src/DepthSurface.h"
rm -f "$sample_dir/Src/DepthSnapper.cpp" "$sample_dir/Src/DepthSnapper.h"
rm -f "$sample_dir/Src/ThumbIndexDialInput.cpp" "$sample_dir/Src/ThumbIndexDialInput.h"
rm -f "$sample_dir/Src/DialGesture.h" "$sample_dir/Src/FingerRotation.h" "$sample_dir/Src/DialContact.h"
cp "$repo_dir/CMakeLists.txt" "$sample_dir/CMakeLists.txt"
cp "$repo_dir"/src/* "$sample_dir/Src/"
cp "$repo_dir/android/AndroidManifest.xml" "$repo_dir/android/build.gradle" \
  "$sample_dir/Projects/Android/"
cp "$repo_dir/android/java/com/oculus/NativeActivity.java" \
  "$sample_dir/java/com/oculus/NativeActivity.java"
cp "$repo_dir/android/java/com/oculus/MusicPanelRenderer.java" \
  "$sample_dir/java/com/oculus/MusicPanelRenderer.java"
cp "$repo_dir/android/java/com/oculus/MusicLibrary.java" \
  "$sample_dir/java/com/oculus/MusicLibrary.java"
cp "$repo_dir/android/java/com/oculus/AppleMusicBrowser.java" \
  "$sample_dir/java/com/oculus/AppleMusicBrowser.java"
cp "$repo_dir/android/java/com/oculus/AppleMusicApi.java" \
  "$sample_dir/java/com/oculus/AppleMusicApi.java"
cp "$repo_dir/android/java/com/oculus/AppleMusicSdk.java" \
  "$sample_dir/java/com/oculus/AppleMusicSdk.java"
mkdir -p "$sample_dir/Projects/Android/libs"
cp "$repo_dir"/android/libs/*.aar "$sample_dir/Projects/Android/libs/"
mkdir -p "$sample_dir/assets"
if [[ -f "$repo_dir/android/assets/music_config.json" ]]; then
  cp "$repo_dir/android/assets/music_config.json" "$sample_dir/assets/music_config.json"
else
  rm -f "$sample_dir/assets/music_config.json"
fi
mkdir -p "$sample_dir/assets/fonts"
cp "$repo_dir/android/assets/fonts/WorkSans-Regular.ttf" \
  "$sample_dir/assets/fonts/WorkSans-Regular.ttf"
cp "$repo_dir/android/assets/fonts/OFL.txt" \
  "$sample_dir/assets/fonts/OFL.txt"
mkdir -p "$sample_dir/assets/covers" "$sample_dir/assets/audio"
cp "$repo_dir"/android/assets/covers/*.jpg "$sample_dir/assets/covers/"
cp "$repo_dir/android/assets/audio/xeno_tone.mp3" "$sample_dir/assets/audio/"
mkdir -p "$sample_dir/res/raw"
mkdir -p "$sample_dir/res/values"
cp "$repo_dir/android/res/values/strings.xml" "$sample_dir/res/values/strings.xml"
cp "$repo_dir/android/res/raw/focus_shift.mp3" "$sample_dir/res/raw/focus_shift.mp3"
cp "$repo_dir/android/res/raw/click.mp3" "$sample_dir/res/raw/click.mp3"
cp "$repo_dir/android/res/raw/wheel_swipe.mp3" "$sample_dir/res/raw/wheel_swipe.mp3"

unity_android="/Applications/Unity/Hub/Editor/6000.6.10f1/PlaybackEngines/AndroidPlayer"
export ANDROID_HOME="${ANDROID_HOME:-$unity_android/SDK}"
export ANDROID_NDK_HOME="${ANDROID_NDK_HOME:-$unity_android/NDK}"
export JAVA_HOME="${JAVA_HOME:-$unity_android/OpenJDK}"
export ANDROID_BUILD_TOOLS_VERSION="${ANDROID_BUILD_TOOLS_VERSION:-36.0.0}"

for required in "$ANDROID_HOME/platforms/android-34" "$ANDROID_HOME/build-tools/$ANDROID_BUILD_TOOLS_VERSION" "$ANDROID_NDK_HOME" "$JAVA_HOME"; do
  if [[ ! -e "$required" ]]; then
    echo "Missing Android build dependency: $required" >&2
    exit 1
  fi
done

gradle_project="$sdk_dir/Samples/XrSamples/XrPassthrough/Projects/Android"
(
  cd "$gradle_project"
  ./gradlew assembleDebug --no-daemon
)

output="$repo_dir/Builds/VirtualCOMAND-Native-debug.apk"
mkdir -p "$repo_dir/Builds"
cp "$gradle_project/build/outputs/apk/debug/XrPassthrough-debug.apk" "$output"
echo "Built $output"
