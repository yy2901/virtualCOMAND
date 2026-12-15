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
    private AppleMusicBrowser appleMusicBrowser;
    private AppleMusicSdk musicKit;
    private android.media.MediaPlayer localPlayer;
    private int localAlbum = -1, localTrack = -1;

    @Override
    protected void onCreate(android.os.Bundle state) {
        super.onCreate(state);
        appleMusicBrowser = new AppleMusicBrowser(this);
        musicKit = new AppleMusicSdk(this);
        musicPanelRenderer = new MusicPanelRenderer(this, appleMusicBrowser, musicKit);
        android.media.AudioAttributes attributes = new android.media.AudioAttributes.Builder()
            // USAGE_GAME follows media volume; sonification is silenced when
            // the headset's system sounds are muted.
            .setUsage(android.media.AudioAttributes.USAGE_GAME)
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

    public int[] renderMusicPanel(int activeTab, int tabFocus, int sidebarFocus,
                                  int section, int level, int focus, int artist, int activeAlbum,
                                  int selectedTrack, int playing, int progress, int mode) {
        return musicPanelRenderer.render(activeTab, tabFocus, sidebarFocus,
                                         section, level, focus,
                                         artist, activeAlbum, selectedTrack, playing,
                                         progress, mode);
    }

    public void attachMusicPanelTexture(int textureName) {
        musicPanelRenderer.attachTexture(textureName);
    }

    public float[] updateMusicPanelTexture() {
        return musicPanelRenderer.updateTexture();
    }

    public void setAppleMusicTabActive(boolean active) {
        appleMusicBrowser.setActive(active && AppleMusicSdk.BROWSER_ENABLED);
    }

    public void attachAppleMusicTexture(int textureName) {
        appleMusicBrowser.attachTexture(textureName);
    }

    public void attachAppleMusicSurface(android.view.Surface surface) {
        appleMusicBrowser.attachSurface(surface);
    }

    public float[] updateAppleMusicTexture() {
        return appleMusicBrowser.updateTexture();
    }

    public void navigateAppleMusic(int kind, int dx, int dy) {
        appleMusicBrowser.navigate(kind, dx, dy);
    }

    public int consumeAppleMusicTabRequest() {
        return appleMusicBrowser.consumeRequestedTab();
    }

    public boolean isMusicKitConfigured() { return musicKit != null && musicKit.configured(); }

    public void navigateMusicKit(int kind, int dx, int dy) {
        if (musicKit != null) musicKit.navigate(kind, dx, dy);
    }

    public boolean consumeMusicKitBrowserRequest() {
        return musicKit != null && musicKit.consumeBrowserRequest();
    }

    @Override protected void onActivityResult(int requestCode, int resultCode,
                                              android.content.Intent data) {
        if (musicKit == null || !musicKit.onActivityResult(requestCode, data))
            super.onActivityResult(requestCode, resultCode, data);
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
        if (musicKit != null) musicKit.pump();
        return musicPanelRenderer.isAnimating();
    }

    @Override protected void onPause() {
        if (appleMusicBrowser != null) appleMusicBrowser.flush();
        super.onPause();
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
        if (appleMusicBrowser != null) appleMusicBrowser.destroy();
        if (musicPanelRenderer != null) musicPanelRenderer.destroy();
        if (musicKit != null) musicKit.destroy();
        super.onDestroy();
    }
}
