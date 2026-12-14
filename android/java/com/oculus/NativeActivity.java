/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 * All rights reserved.
 *
 * Licensed under the Oculus SDK License Agreement (the "License");
 * you may not use the Oculus SDK except in compliance with the License,
 * which is provided at the time of installation or download, or which
 * otherwise accompanies this software in either electronic or hard copy form.
 *
 * You may obtain a copy of the License at
 * https://developer.oculus.com/licenses/oculussdk/
 *
 * Unless required by applicable law or agreed to in writing, the Oculus SDK
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
// Copyright (c) Facebook Technologies, LLC and its affiliates. All Rights reserved.
package com.oculus;

public class NativeActivity extends android.app.NativeActivity {
    private android.media.SoundPool focusSoundPool;
    private int focusSoundId;
    private volatile boolean focusSoundReady;
    private int clickSoundId;
    private volatile boolean clickSoundReady;
    private int swipeSoundId;
    private volatile boolean swipeSoundReady;
    private MusicPanelRenderer musicPanelRenderer;
    private android.media.MediaPlayer localPlayer;
    private int localAlbum = -1, localTrack = -1;

    @Override
    protected void onCreate(android.os.Bundle state) {
        super.onCreate(state);
        musicPanelRenderer = new MusicPanelRenderer(this);
        android.media.AudioAttributes attributes = new android.media.AudioAttributes.Builder()
            .setUsage(android.media.AudioAttributes.USAGE_ASSISTANCE_SONIFICATION)
            .setContentType(android.media.AudioAttributes.CONTENT_TYPE_SONIFICATION)
            .build();
        focusSoundPool = new android.media.SoundPool.Builder()
            .setMaxStreams(4).setAudioAttributes(attributes).build();
        focusSoundPool.setOnLoadCompleteListener((pool, sampleId, status) -> {
            if (sampleId == focusSoundId && status == 0) focusSoundReady = true;
            if (sampleId == clickSoundId && status == 0) clickSoundReady = true;
            if (sampleId == swipeSoundId && status == 0) swipeSoundReady = true;
        });
        focusSoundId = focusSoundPool.load(this,
            com.virtualcomand.nativeopenxr.R.raw.focus_shift, 1);
        clickSoundId = focusSoundPool.load(this,
            com.virtualcomand.nativeopenxr.R.raw.click, 1);
        swipeSoundId = focusSoundPool.load(this,
            com.virtualcomand.nativeopenxr.R.raw.wheel_swipe, 1);
    }

    public void playFocusSound() {
        if (focusSoundReady && focusSoundPool != null)
            focusSoundPool.play(focusSoundId, 0.65f, 0.65f, 1, 0, 1.0f);
    }

    public void playClickSound() {
        if (clickSoundReady && focusSoundPool != null)
            focusSoundPool.play(clickSoundId, 0.70f, 0.70f, 1, 0, 1.0f);
    }

    public void playSwipeSound() {
        if (swipeSoundReady && focusSoundPool != null)
            focusSoundPool.play(swipeSoundId, 0.70f, 0.70f, 1, 0, 1.0f);
    }

    public int[] renderMusicPanel(int section, int level, int focus, int artist,
                                  int activeAlbum, int selectedTrack,
                                  int playing, int progress, int mode) {
        return musicPanelRenderer.render(section, level, focus, artist,
                                         activeAlbum, selectedTrack, playing, progress, mode);
    }

    public void syncMusicPlayback(int album, int track, int playing, int progress) {
        if (album < 0 || album >= MusicLibrary.ALBUMS.length ||
            track < 0 || track >= MusicLibrary.ALBUMS[album].tracks.length) {
            if (localPlayer != null) { localPlayer.release(); localPlayer = null; }
            localAlbum = localTrack = -1;
            return;
        }
        try {
            if (localPlayer == null || localAlbum != album || localTrack != track) {
                if (localPlayer != null) localPlayer.release();
                localPlayer = new android.media.MediaPlayer();
                try (android.content.res.AssetFileDescriptor audio =
                         getAssets().openFd("audio/xeno_tone.mp3")) {
                    localPlayer.setDataSource(audio.getFileDescriptor(),
                        audio.getStartOffset(), audio.getLength());
                }
                localPlayer.prepare();
                localPlayer.setLooping(true);
                localAlbum = album; localTrack = track;
            }
            int target = localPlayer.getDuration() * Math.max(0,Math.min(1000,progress)) / 1000;
            localPlayer.seekTo(target);
            if (playing != 0 && !localPlayer.isPlaying()) localPlayer.start();
            if (playing == 0 && localPlayer.isPlaying()) localPlayer.pause();
        } catch (Exception error) {
            android.util.Log.e("VirtualCOMAND", "Local Xeno Tone playback failed", error);
            if (localPlayer != null) localPlayer.release();
            localPlayer = null;
        }
    }

    public int getMusicPositionPermille() {
        if (localPlayer == null || !localPlayer.isPlaying() || localPlayer.getDuration() <= 0)
            return -1;
        return localPlayer.getCurrentPosition() * 1000 / localPlayer.getDuration();
    }

    public boolean isMusicPanelAnimating() {
        return musicPanelRenderer.isAnimating();
    }

    @Override
    protected void onDestroy() {
        focusSoundReady = false;
        clickSoundReady = false;
        swipeSoundReady = false;
        if (focusSoundPool != null) focusSoundPool.release();
        focusSoundPool = null;
        if (localPlayer != null) localPlayer.release();
        localPlayer = null;
        super.onDestroy();
    }
}
