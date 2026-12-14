package com.oculus;

import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import com.apple.android.sdk.authentication.AuthenticationFactory;
import com.apple.android.sdk.authentication.AuthenticationManager;
import com.apple.android.sdk.authentication.TokenProvider;
import com.apple.android.sdk.authentication.TokenResult;
import com.apple.android.music.playback.controller.MediaPlayerController;
import com.apple.android.music.playback.controller.MediaPlayerControllerFactory;
import com.apple.android.music.playback.model.MediaContainerType;
import com.apple.android.music.playback.model.MediaItemType;
import com.apple.android.music.playback.model.PlaybackState;
import com.apple.android.music.playback.queue.LibraryPlaybackQueueItemProvider;
import org.json.JSONArray;
import org.json.JSONObject;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;

/** Native Android MusicKit authorization, personal library, and streaming playback. */
final class AppleMusicSdk {
    static final int AUTH_REQUEST = 4047;
    static final String[] SECTIONS = {"Playlists", "Albums", "Artists", "Now Playing"};
    static final class Item {
        final String id, type, title, subtitle, artwork;
        volatile android.graphics.Bitmap cover;
        volatile boolean coverRequested;
        Item(JSONObject resource) {
            id = resource.optString("id");
            type = resource.optString("type");
            JSONObject attributes = resource.optJSONObject("attributes");
            title = attributes == null ? "Untitled" :
                attributes.optString("name", attributes.optString("title", "Untitled"));
            subtitle = attributes == null ? "" : attributes.optString("artistName", "");
            JSONObject art = attributes == null ? null : attributes.optJSONObject("artwork");
            artwork = art == null ? "" : art.optString("url", "")
                .replace("{w}", "300").replace("{h}", "300");
        }
    }

    private final NativeActivity activity;
    private final AppleMusicApi api;
    private final SharedPreferences prefs;
    private final AuthenticationManager auth;
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private final ExecutorService artworkWorker = Executors.newFixedThreadPool(3);
    private final Handler main = new Handler(Looper.getMainLooper());
    private final TokenProvider tokens;
    private final AtomicBoolean requestedBrowser = new AtomicBoolean();
    private final AtomicInteger requestSequence = new AtomicInteger();
    private MediaPlayerController player;
    private volatile List<Item> items = Collections.emptyList();
    private volatile String status;
    private volatile int version, section = 1, focus, level;
    private volatile String parentArtistId;
    private volatile String nowTitle = "Nothing playing";
    private volatile boolean playing;
    private volatile boolean loginInProgress;
    private volatile int progress;
    private long lastPump;

    AppleMusicSdk(NativeActivity activity) {
        this.activity = activity;
        api = new AppleMusicApi(activity);
        prefs = activity.getSharedPreferences("music_kit", NativeActivity.MODE_PRIVATE);
        auth = AuthenticationFactory.createAuthenticationManager(activity);
        tokens = new TokenProvider() {
            @Override public String getDeveloperToken() { return api.developerToken(); }
            @Override public String getUserToken() { return prefs.getString("user", null); }
            @Override public String getAppleMusicStoreFrontId() {
                return prefs.getString("apple_storefront", null);
            }
        };
        status = !api.isConfigured() ? "MusicKit token missing or expired" :
            connected() ? "Loading Apple Music library" : "Connect Apple Music";
        if (connected()) refresh();
    }

    boolean configured() { return api.isConfigured(); }
    boolean connected() { return tokens.getUserToken() != null; }
    int version() { return version; }
    int section() { return section; }
    int focus() { return focus; }
    int level() { return level; }
    List<Item> items() { return items; }
    String status() { return status; }
    String nowTitle() { return nowTitle; }
    boolean playing() { return playing; }
    int progress() { return progress; }
    boolean consumeBrowserRequest() { return requestedBrowser.getAndSet(false); }

    void login() {
        if (!configured() || loginInProgress) return;
        loginInProgress = true;
        main.post(() -> {
            try {
                Intent intent = auth.createIntentBuilder(tokens.getDeveloperToken())
                    .setHideStartScreen(false)
                    .setStartScreenMessage("Connect Apple Music to play your library")
                    .build();
                activity.startActivityForResult(intent, AUTH_REQUEST);
                status = "Opening Apple Music sign-in"; ++version;
            } catch (RuntimeException error) {
                loginInProgress = false;
                status = "Apple Music sign-in unavailable"; ++version;
                android.util.Log.e("VirtualCOMAND", "MusicKit sign-in failed", error);
            }
        });
    }

    boolean onActivityResult(int requestCode, Intent data) {
        if (requestCode != AUTH_REQUEST) return false;
        loginInProgress = false;
        try {
            TokenResult result = auth.handleTokenResult(data);
            if (result.isError()) {
                status = "Apple Music sign-in: " + result.getError(); ++version;
                return true;
            }
            prefs.edit().putString("user", result.getMusicUserToken())
                .putString("storefront", result.getStorefrontId())
                .putString("apple_storefront", result.getAppleMusicStorefrontId()).apply();
            status = "Loading Apple Music library"; ++version;
            if (player != null)
                player.getPlaybackStoreConfiguration().notifyTokenChanged(activity, tokens);
            refresh();
        } catch (RuntimeException error) {
            status = "Apple Music sign-in failed"; ++version;
            android.util.Log.e("VirtualCOMAND", "MusicKit result failed", error);
        }
        return true;
    }

    void navigate(int kind, int dx, int dy) {
        if (kind == 3) { // Multi-finger swipe: switch Library section.
            if (section == 3 && dx != 0) { skip(dx); return; }
            if (section == 3 && dy > 0) { requestedBrowser.set(true); return; }
            section = Math.max(0, Math.min(3, section + (dx != 0 ? dx : dy)));
            level = 0; focus = 0; items = Collections.emptyList(); ++version; refresh(); return;
        }
        if (kind == 0 || kind == 1) {
            if (section == 3) {
                int delta = kind == 0 ? dx : dx - dy;
                seek(delta * 4000L);
            } else {
                int delta = kind == 0 ? dx : dy != 0 ? -dy : dx;
                focus = Math.max(0, Math.min(items.size() - 1 + (level > 0 ? 1 : 0), focus + delta));
                requestVisibleArtwork();
                ++version;
            }
            return;
        }
        if (kind != 2) return;
        if (!connected()) { login(); return; }
        if (section == 3) { togglePlayback(); return; }
        if (level > 0 && focus == 0) {
            if (section == 2 && level == 2 && parentArtistId != null) {
                level = 1; focus = 0; items = Collections.emptyList(); ++version;
                fetch("v1/me/library/artists/" + android.net.Uri.encode(parentArtistId) +
                    "/albums?limit=100", section, 1);
            } else { level = 0; focus = 0; items = Collections.emptyList(); ++version; refresh(); }
            return;
        }
        if (items.isEmpty()) return;
        Item item = items.get(Math.min(focus - (level > 0 ? 1 : 0), items.size() - 1));
        if (level == 0 || section == 2 && level == 1) {
            open(item); return;
        }
        play(item);
    }

    private void refresh() {
        if (!connected() || section == 3 || level != 0) return;
        status = "Loading " + SECTIONS[section]; ++version;
        final int requestedSection = section;
        final String path = "v1/me/library/" +
            (requestedSection == 0 ? "playlists" : requestedSection == 1 ? "albums" : "artists") +
            "?limit=40";
        fetch(path, requestedSection, 0);
    }

    private void open(Item item) {
        final boolean artistAlbum = section == 2 && level == 1;
        String kind = artistAlbum || section == 1 ? "albums" : section == 0 ? "playlists" : "artists";
        String relationship = section == 2 && !artistAlbum ? "albums" : "tracks";
        if (section == 2 && !artistAlbum) parentArtistId = item.id;
        level = artistAlbum ? 2 : 1; focus = 0; items = Collections.emptyList();
        status = "Loading " + item.title; ++version;
        fetch("v1/me/library/" + kind + "/" +
            android.net.Uri.encode(item.id) + "/" + relationship + "?limit=100", section, level);
    }

    private void fetch(String path, int requestedSection, int requestedLevel) {
        final int request = requestSequence.incrementAndGet();
        worker.execute(() -> {
            try {
                ArrayList<Item> result = new ArrayList<>();
                String next = path;
                while (next != null && result.size() < 200) {
                    JSONObject response = api.get(next, tokens.getUserToken());
                    JSONArray data = response.optJSONArray("data");
                    if (data != null) for (int i = 0; i < data.length(); ++i)
                        result.add(new Item(data.getJSONObject(i)));
                    next = response.optString("next", null);
                    if (next != null && next.startsWith("/")) next = next.substring(1);
                    if (next != null && !next.startsWith("v1/")) next = null;
                }
                if (requestSequence.get() == request &&
                    section == requestedSection && level == requestedLevel) {
                    items = Collections.unmodifiableList(result);
                    focus = 0;
                    status = result.isEmpty() ? "Your Apple Music library is empty" : "";
                    ++version;
                    requestVisibleArtwork();
                }
            } catch (Exception error) {
                if (requestSequence.get() == request) {
                    status = "Library request failed: " + error.getMessage(); ++version;
                }
                android.util.Log.w("VirtualCOMAND", "Apple Music library request failed", error);
            }
        });
    }

    private void requestVisibleArtwork() {
        List<Item> current = items;
        for (int i = Math.max(0,focus-1); i < Math.min(current.size(),focus+3); ++i) {
            Item item = current.get(i);
            if (!item.coverRequested && item.artwork.startsWith("https://")) {
                item.coverRequested = true;
                artworkWorker.execute(() -> loadArtwork(item));
            }
        }
    }

    private void loadArtwork(Item item) {
        if (!item.artwork.startsWith("https://")) return;
        try {
            java.net.HttpURLConnection connection = (java.net.HttpURLConnection)
                new java.net.URL(item.artwork).openConnection();
            connection.setConnectTimeout(5000); connection.setReadTimeout(5000);
            try (java.io.InputStream input = connection.getInputStream()) {
                item.cover = android.graphics.BitmapFactory.decodeStream(input);
                ++version;
            } finally { connection.disconnect(); }
        } catch (Exception ignored) { }
    }

    private void ensurePlayer() {
        if (player == null) player = MediaPlayerControllerFactory.createLocalController(activity, tokens);
    }

    private void play(Item item) {
        try {
            ensurePlayer();
            LibraryPlaybackQueueItemProvider.Builder builder =
                new LibraryPlaybackQueueItemProvider.Builder();
            builder.items(MediaItemType.SONG, item.id);
            player.prepare(builder.build(), true);
            nowTitle = item.title; playing = true; ++version;
        } catch (RuntimeException error) {
            status = "Apple Music playback failed"; ++version;
            android.util.Log.e("VirtualCOMAND", "MusicKit playback failed", error);
        }
    }

    private void togglePlayback() {
        if (player == null) return;
        if (playing) player.pause(); else player.play();
        playing = !playing; ++version;
    }

    private void skip(int direction) {
        if (player == null) return;
        if (direction > 0 && player.canSkipToNextItem()) player.skipToNextItem();
        if (direction < 0 && player.canSkipToPreviousItem()) player.skipToPreviousItem();
        ++version;
    }

    void pump() {
        if (player == null || android.os.SystemClock.uptimeMillis()-lastPump < 250) return;
        lastPump = android.os.SystemClock.uptimeMillis();
        try {
            boolean nextPlaying = player.getPlaybackState() == PlaybackState.PLAYING;
            long duration = player.getDuration();
            int nextProgress = duration > 0 ? (int)Math.max(0,
                Math.min(1000, player.getCurrentPosition() * 1000 / duration)) : 0;
            com.apple.android.music.playback.model.PlayerQueueItem current = player.getCurrentItem();
            String nextTitle = current == null || current.getItem() == null ? nowTitle :
                current.getItem().getTitle();
            if (nextTitle == null) nextTitle = nowTitle;
            if (nextPlaying != playing || nextProgress != progress || !nextTitle.equals(nowTitle)) {
                playing = nextPlaying; progress = nextProgress; nowTitle = nextTitle; ++version;
            }
        } catch (RuntimeException error) {
            android.util.Log.w("VirtualCOMAND", "MusicKit player state unavailable", error);
        }
    }

    private void seek(long delta) {
        if (player == null || !player.canSeek()) return;
        long duration = player.getDuration();
        long target = Math.max(0, player.getCurrentPosition() + delta);
        if (duration > 0) target = Math.min(duration, target);
        player.seekToPosition(target); ++version;
    }

    void destroy() {
        worker.shutdownNow();
        artworkWorker.shutdownNow();
        if (player != null) { player.release(); player = null; }
    }
}
