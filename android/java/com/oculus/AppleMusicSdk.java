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
    static final String[] SECTIONS = {"Playlists", "Albums", "Artists"};
    static final int TABS = 0, SIDEBAR = 1, CENTER = 2, NOW = 3; // focus regions
    static final boolean BROWSER_ENABLED = true;
    private static final int LAST_TAB = BROWSER_ENABLED ? 1 : 0;
    static final class Item {
        final String id, type, title, subtitle;
        volatile String artwork; // Artists may fill this later with an album cover.
        volatile android.graphics.Bitmap cover;
        Item(JSONObject resource) {
            id = resource.optString("id");
            type = resource.optString("type");
            JSONObject attributes = resource.optJSONObject("attributes");
            title = attributes == null ? "Untitled" :
                attributes.optString("name", attributes.optString("title", "Untitled"));
            subtitle = attributes == null ? "" : attributes.optString("artistName", "");
            JSONObject art = attributes == null ? null : attributes.optJSONObject("artwork");
            if (art == null) art = catalogArtwork(resource);
            artwork = art == null ? "" : art.optString("url", "")
                .replace("{w}", "300").replace("{h}", "300");
        }

        // Library artists carry only a name; their photo lives on the included catalog artist.
        private static JSONObject catalogArtwork(JSONObject resource) {
            JSONObject relationships = resource.optJSONObject("relationships");
            JSONObject catalog = relationships == null ? null : relationships.optJSONObject("catalog");
            JSONArray data = catalog == null ? null : catalog.optJSONArray("data");
            JSONObject artist = data == null ? null : data.optJSONObject(0);
            JSONObject attributes = artist == null ? null : artist.optJSONObject("attributes");
            return attributes == null ? null : attributes.optJSONObject("artwork");
        }
    }

    /** One menu level: the library list it shows and its heading. */
    private static final class Page {
        final String path, heading;
        Page(String path, String heading) { this.path = path; this.heading = heading; }
    }

    private static final class CachedList {
        final List<Item> items;
        final long time;
        CachedList(List<Item> items, long time) { this.items = items; this.time = time; }
    }
    private static final long LIST_TTL_MS = 10 * 60_000;
    private static final long DISK_MAX_AGE_MS = 7L * 24 * 60 * 60_000;
    private final java.io.File libraryCacheDir;
    private final java.util.Map<String, CachedList> listCache =
        java.util.Collections.synchronizedMap(new java.util.LinkedHashMap<String, CachedList>(16, 0.75f, true) {
            @Override protected boolean removeEldestEntry(java.util.Map.Entry<String, CachedList> eldest) {
                return size() > 30;
            }
        });
    private final android.util.LruCache<String, android.graphics.Bitmap> covers =
        new android.util.LruCache<String, android.graphics.Bitmap>(24 * 1024 * 1024) {
            @Override protected int sizeOf(String url, android.graphics.Bitmap bitmap) {
                return bitmap.getByteCount();
            }
        };
    private final java.util.Set<String> coversInFlight =
        java.util.concurrent.ConcurrentHashMap.newKeySet();
    private final java.util.Map<String, Long> failedCovers =
        new java.util.concurrent.ConcurrentHashMap<>();
    // Artist id -> first album cover URL ("" when the artist has none).
    private final java.util.Map<String, String> artistFallback =
        new java.util.concurrent.ConcurrentHashMap<>();
    private final java.util.Set<String> artistLookups =
        java.util.concurrent.ConcurrentHashMap.newKeySet();
    // Each section keeps its own page stack; each list path remembers its focused item id.
    private final List<ArrayList<Page>> stacks = new ArrayList<>();
    private final java.util.Map<String, String> selections =
        new java.util.concurrent.ConcurrentHashMap<>();
    private volatile String currentPath, itemsPath;
    private volatile String nowArtwork;
    private volatile int nowButton = 1; // 0 previous, 1 play/pause, 2 next
    private volatile boolean buttonFocus; // Meta D-pad selects transport buttons.
    // Dial/Wheel/Pad: Now Playing ignores seek/skip until a tap unlocks it.
    private volatile boolean nowEngaged;
    private volatile int region = CENTER;
    private volatile int tabFocus; // 0 Library, 1 Web browser
    private volatile int sidebarFocus = 1;
    private volatile boolean backFocus; // Back button above the cover flow (level > 0).
    private volatile String heading = SECTIONS[1];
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
    private volatile String nowTitle = "Nothing playing";
    private volatile boolean playing;
    private volatile boolean loginInProgress;
    private volatile int progress;
    private static final long SEEK_SETTLE_MS = 400;
    private static final long SEEK_END_GUARD_MS = 1500;
    private long pendingSeekMs = -1;
    private long lastSeekInputMs;
    private long lastPump;

    AppleMusicSdk(NativeActivity activity) {
        this.activity = activity;
        try { // Disk cache for public artwork responses across launches.
            if (android.net.http.HttpResponseCache.getInstalled() == null)
                android.net.http.HttpResponseCache.install(
                    new java.io.File(activity.getCacheDir(), "http"), 32L * 1024 * 1024);
        } catch (java.io.IOException error) {
            android.util.Log.w("VirtualCOMAND", "HTTP cache unavailable", error);
        }
        libraryCacheDir = new java.io.File(activity.getCacheDir(), "library");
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
        for (int i = 0; i < SECTIONS.length; ++i) {
            ArrayList<Page> stack = new ArrayList<>();
            stack.add(new Page(topPath(i), SECTIONS[i]));
            stacks.add(stack);
        }
        if (connected()) enter();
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
    int nowButton() { return buttonFocus ? nowButton : 1; }
    boolean nowEngaged() { return nowEngaged; }
    int region() { return region; }
    int tabFocus() { return tabFocus; }
    int sidebarFocus() { return sidebarFocus; }
    boolean backFocus() { return backFocus; }
    String heading() { return heading; }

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
            clearLibraryCache();
            if (player != null)
                player.getPlaybackStoreConfiguration().notifyTokenChanged(activity, tokens);
            enter();
        } catch (RuntimeException error) {
            status = "Apple Music sign-in failed"; ++version;
            android.util.Log.e("VirtualCOMAND", "MusicKit result failed", error);
        }
        return true;
    }

    private static final int SWIPE = 0, CONTINUOUS = 1, META = 2;

    /**
     * Four focus regions: TABS (Library / Web pills, top centre), CENTER (Back and the
     * full-width cover flow), and along the bottom SIDEBAR (sections, left) beside NOW
     * (Now Playing).
     * kind 3: Pad/Wheel multi-finger swipe jumps between regions (horizontal skips in NOW).
     * kind 1: Pad single-finger movement, continuous D-pad inside and across regions.
     * kind 0: Wheel dial, linear previous/next: tabs, Back, covers, sections, Now Playing.
     * kind 4: META D-pad; in NOW, left/right choose a transport button (never seeks).
     * kind 2: Dial/Wheel/Pad select; the first tap in NOW only unlocks seek/skip/play.
     * kind 5: META select, acting immediately in NOW.
     * In NOW, Dial/Wheel/Pad seek and skip only after that unlocking tap.
     */
    void navigate(int kind, int dx, int dy) {
        if (kind == 0) { dial(dx); return; }
        if (kind == 3) { swipe(dx, dy); return; }
        if (kind == 1 || kind == 4) { dpad(dx, dy, kind == 4 ? META : CONTINUOUS); return; }
        if (kind != 2 && kind != 5) return;
        if (!connected()) { login(); return; }
        switch (region) {
            case TABS:
                if (tabFocus == 1) openBrowser(); else region = CENTER;
                ++version; return;
            case SIDEBAR: openSection(sidebarFocus); return;
            case NOW:
                if (kind == 2 && !nowEngaged) { nowEngaged = true; ++version; return; }
                nowEngaged = true;
                if (buttonFocus && nowButton != 1) skip(nowButton == 0 ? -1 : 1);
                else togglePlayback();
                return;
            default: break;
        }
        if (backFocus) { goBack(); return; }
        List<Item> current = items;
        if (current.isEmpty()) return;
        Item item = current.get(Math.min(focus, current.size() - 1));
        if (level == 0 || section == 2 && level == 1) { open(item); return; }
        play(item);
    }

    private void openBrowser() {
        region = CENTER; tabFocus = 0;
        if (BROWSER_ENABLED) requestedBrowser.set(true);
    }

    private void focusRegion(int target) {
        region = target;
        if (target != CENTER) backFocus = false;
        if (target == TABS) tabFocus = 0;
        if (target == SIDEBAR) sidebarFocus = section;
        if (target != NOW) { buttonFocus = false; nowButton = 1; }
        nowEngaged = false;
    }

    // Up from the cover flow selects Back when there is one, otherwise the tab bar.
    private void up() {
        if (region == CENTER && !backFocus && level > 0) backFocus = true;
        else focusRegion(TABS);
    }

    private void swipe(int dx, int dy) {
        buttonFocus = false; nowButton = 1;
        if (dx == 0 && dy == 0) return;
        switch (region) {
            case TABS:
                if (dx != 0) tabFocus = Math.max(0, Math.min(LAST_TAB, tabFocus + dx));
                else if (dy > 0) focusRegion(CENTER);
                else return;
                break;
            case SIDEBAR:
                if (dx > 0) focusRegion(NOW);
                else if (dy < 0) focusRegion(CENTER);
                else return;
                break;
            case NOW:
                if (dx != 0 && nowEngaged) { skip(dx); return; }
                if (dx < 0) focusRegion(SIDEBAR);
                else if (dy < 0) focusRegion(CENTER);
                else return;
                break;
            default:
                if (dy < 0) up();
                else if (dy > 0) { if (backFocus) backFocus = false; else focusRegion(NOW); }
                else return;
        }
        ++version;
    }

    private void dpad(int dx, int dy, int mode) {
        if (mode != META) { buttonFocus = false; nowButton = 1; }
        if (dx == 0 && dy == 0) return;
        switch (region) {
            case TABS:
                if (dx != 0) tabFocus = Math.max(0, Math.min(LAST_TAB, tabFocus + dx));
                else if (dy > 0) focusRegion(CENTER);
                else return;
                break;
            case SIDEBAR:
                if (dy < 0 && sidebarFocus == 0) focusRegion(CENTER);
                else if (dy > 0 && sidebarFocus == SECTIONS.length - 1) return;
                else if (dy != 0) sidebarFocus += dy > 0 ? 1 : -1;
                else if (dx > 0) focusRegion(NOW);
                else return;
                break;
            case NOW:
                if (dy < 0) focusRegion(CENTER);
                else if (dx == 0) return;
                else if (mode == META) {
                    // Left past the previous-track button reaches the sections beside it.
                    if (dx < 0 && buttonFocus && nowButton == 0) focusRegion(SIDEBAR);
                    else { buttonFocus = true; nowButton = Math.max(0, Math.min(2, nowButton + dx)); }
                } else if (nowEngaged) { seek(dx * 4000L); return; }
                else if (dx < 0) focusRegion(SIDEBAR);
                else return;
                break;
            default:
                if (backFocus) {
                    if (dy > 0 || dx > 0) backFocus = false;
                    else if (dy < 0) focusRegion(TABS);
                    else return;
                } else if (dx < 0 && focus == 0) {
                    if (level > 0) backFocus = true; else return;
                }
                else if (dx != 0) moveFocus(dx);
                else if (dy < 0) up();
                else if (dy > 0) focusRegion(NOW);
                else return;
        }
        if (mode == META && region == NOW) nowEngaged = true;
        ++version;
    }

    private void dial(int steps) {
        buttonFocus = false; nowButton = 1;
        if (region == NOW) {
            if (nowEngaged && player != null) seek(steps * 4000L);
            else if (steps < 0) {
                focusRegion(SIDEBAR); sidebarFocus = SECTIONS.length - 1; ++version;
            }
            return;
        }
        int direction = steps > 0 ? 1 : -1;
        for (int i = 0; i < Math.abs(steps); ++i) {
            if (region == TABS) {
                if (direction > 0 && tabFocus == LAST_TAB) {
                    focusRegion(CENTER); backFocus = level > 0;
                } else tabFocus = Math.max(0, Math.min(LAST_TAB, tabFocus + direction));
            } else if (region == SIDEBAR) {
                if (direction < 0 && sidebarFocus == 0) {
                    focusRegion(CENTER);
                    focus = Math.max(0, items.size() - 1);
                    backFocus = items.isEmpty() && level > 0;
                } else if (direction > 0 && sidebarFocus == SECTIONS.length - 1) {
                    focusRegion(NOW); break;
                } else sidebarFocus += direction;
            } else if (backFocus) {
                if (direction > 0) backFocus = false;
                else { focusRegion(TABS); tabFocus = LAST_TAB; }
            } else if (direction < 0 && focus == 0) {
                if (level > 0) backFocus = true;
                else { focusRegion(TABS); tabFocus = LAST_TAB; }
            } else if (direction > 0 && focus >= items.size() - 1) {
                focusRegion(SIDEBAR); sidebarFocus = 0;
            } else moveFocus(direction);
        }
        ++version;
    }

    private void goBack() {
        remember();
        backFocus = false;
        ArrayList<Page> stack = stacks.get(section);
        if (stack.size() > 1) stack.remove(stack.size() - 1);
        enter();
    }

    private void moveFocus(int delta) {
        focus = Math.max(0, Math.min(Math.max(0, items.size() - 1), focus + delta));
        requestVisibleArtwork();
    }

    // Another section resumes at the level and item it was left on; the current one goes home.
    private void openSection(int target) {
        focusRegion(CENTER);
        ArrayList<Page> stack = stacks.get(target);
        if (target == section && stack.size() == 1) { ++version; return; }
        remember();
        if (target == section) while (stack.size() > 1) stack.remove(stack.size() - 1);
        section = target; backFocus = false;
        enter();
    }

    private static String topPath(int section) {
        return section == 0 ? "v1/me/library/playlists?limit=40" :
            section == 1 ? "v1/me/library/albums?limit=40" :
            "v1/me/library/artists?limit=40&include=catalog";
    }

    private static String artistAlbumsPath(String artistId) {
        return "v1/me/library/artists/" + android.net.Uri.encode(artistId) + "/albums?limit=100";
    }

    private void open(Item item) {
        final boolean artistAlbum = section == 2 && level == 1;
        String path = section == 2 && !artistAlbum ? artistAlbumsPath(item.id) :
            "v1/me/library/" + (artistAlbum || section == 1 ? "albums" : "playlists") + "/" +
            android.net.Uri.encode(item.id) + "/tracks?limit=100";
        remember();
        stacks.get(section).add(new Page(path, item.title));
        backFocus = false;
        enter();
    }

    private void remember() {
        List<Item> current = items;
        String path = itemsPath;
        int index = focus;
        if (path != null && index < current.size()) selections.put(path, current.get(index).id);
    }

    // Shows the top page of the current section; a cached list replaces the old one in place.
    private void enter() {
        ArrayList<Page> stack = stacks.get(section);
        Page page = stack.get(stack.size() - 1);
        currentPath = page.path;
        level = stack.size() - 1; heading = page.heading;
        if (!connected()) { ++version; return; }
        if (listCache.get(page.path) == null) {
            items = Collections.emptyList(); itemsPath = null; focus = 0;
            status = "Loading " + page.heading; ++version;
        }
        fetch(page.path);
    }

    /**
     * Stale-while-revalidate: memory, then the app-private disk cache, are shown at once; the
     * network is only asked when the cached copy is older than LIST_TTL_MS.
     */
    private void fetch(String path) {
        final int request = requestSequence.incrementAndGet();
        CachedList cached = listCache.get(path);
        if (cached != null) show(cached.items, request, path);
        if (cached != null && System.currentTimeMillis() - cached.time < LIST_TTL_MS) return;
        worker.execute(() -> {
            CachedList stored = cached;
            if (stored == null) {
                stored = readDisk(path);
                if (stored != null) {
                    listCache.put(path, stored);
                    show(stored.items, request, path);
                    if (System.currentTimeMillis() - stored.time < LIST_TTL_MS) return;
                }
            }
            try {
                show(download(path).items, request, path);
            } catch (Exception error) {
                if (stored == null && requestSequence.get() == request) {
                    status = "Library request failed: " + error.getMessage(); ++version;
                }
                android.util.Log.w("VirtualCOMAND", "Apple Music library request failed", error);
            }
        });
    }

    private CachedList download(String path) throws Exception {
        JSONArray raw = new JSONArray();
        String next = path;
        java.util.regex.Matcher includeMatch =
            java.util.regex.Pattern.compile("include=[^&]*").matcher(path);
        String include = includeMatch.find() ? includeMatch.group() : null;
        while (next != null && raw.length() < 200) {
            JSONObject response = api.get(next, tokens.getUserToken());
            JSONArray data = response.optJSONArray("data");
            if (data != null) for (int i = 0; i < data.length(); ++i) raw.put(data.get(i));
            next = response.optString("next", null);
            if (next != null && next.startsWith("/")) next = next.substring(1);
            if (next != null && !next.startsWith("v1/")) next = null;
            // The API's next link drops include=, so later artist pages would lose photos.
            if (next != null && include != null && !next.contains("include="))
                next += (next.contains("?") ? "&" : "?") + include;
        }
        CachedList fresh = new CachedList(parse(raw), System.currentTimeMillis());
        listCache.put(path, fresh);
        writeDisk(path, raw, fresh.time);
        return fresh;
    }

    // Focus follows the item already shown for this list, else the one remembered for it.
    private void show(List<Item> loaded, int request, String path) {
        if (requestSequence.get() != request || !path.equals(currentPath)) return;
        List<Item> previous = items;
        int previousFocus = focus;
        String focusedId = path.equals(itemsPath) && previousFocus < previous.size() ?
            previous.get(previousFocus).id : selections.get(path);
        for (Item item : loaded) {
            if (item.artwork.isEmpty()) {
                String fallback = artistFallback.get(item.id);
                if (fallback != null) item.artwork = fallback;
            }
            if (item.cover == null && !item.artwork.isEmpty()) item.cover = covers.get(item.artwork);
        }
        items = loaded; itemsPath = path;
        int restored = 0;
        if (focusedId != null)
            for (int i = 0; i < loaded.size(); ++i)
                if (focusedId.equals(loaded.get(i).id)) { restored = i; break; }
        focus = restored;
        status = loaded.isEmpty() ? "Your Apple Music library is empty" : "";
        ++version;
        requestVisibleArtwork();
    }

    private static List<Item> parse(JSONArray raw) throws org.json.JSONException {
        ArrayList<Item> result = new ArrayList<>();
        for (int i = 0; i < raw.length(); ++i) result.add(new Item(raw.getJSONObject(i)));
        return Collections.unmodifiableList(result);
    }

    private java.io.File diskFile(String path) {
        try {
            byte[] hash = java.security.MessageDigest.getInstance("SHA-256")
                .digest(path.getBytes(java.nio.charset.StandardCharsets.UTF_8));
            StringBuilder name = new StringBuilder();
            for (int i = 0; i < 16; ++i) name.append(String.format("%02x", hash[i]));
            return new java.io.File(libraryCacheDir, name + ".json");
        } catch (java.security.NoSuchAlgorithmException impossible) {
            throw new IllegalStateException(impossible);
        }
    }

    private CachedList readDisk(String path) {
        java.io.File file = diskFile(path);
        if (!file.isFile()) return null;
        try {
            String json = new String(java.nio.file.Files.readAllBytes(file.toPath()),
                java.nio.charset.StandardCharsets.UTF_8);
            JSONObject stored = new JSONObject(json);
            long time = stored.getLong("time");
            if (System.currentTimeMillis() - time > DISK_MAX_AGE_MS) return null;
            return new CachedList(parse(stored.getJSONArray("data")), time);
        } catch (Exception corrupt) {
            file.delete();
            return null;
        }
    }

    private void writeDisk(String path, JSONArray raw, long time) {
        try {
            if (!libraryCacheDir.isDirectory() && !libraryCacheDir.mkdirs()) return;
            java.io.File file = diskFile(path);
            java.io.File temp = new java.io.File(file.getPath() + ".tmp");
            JSONObject stored = new JSONObject().put("time", time).put("data", raw);
            java.nio.file.Files.write(temp.toPath(),
                stored.toString().getBytes(java.nio.charset.StandardCharsets.UTF_8));
            if (!temp.renameTo(file)) temp.delete();
        } catch (Exception error) {
            android.util.Log.w("VirtualCOMAND", "Library cache write failed", error);
        }
    }

    private void clearLibraryCache() {
        listCache.clear();
        java.io.File[] files = libraryCacheDir.listFiles();
        if (files != null) for (java.io.File file : files) file.delete();
    }

    // Only covers near the focus are requested; decoded covers are shared by URL.
    private void requestVisibleArtwork() {
        List<Item> current = items;
        for (int i = Math.max(0,focus-2); i < Math.min(current.size(),focus+4); ++i) {
            Item item = current.get(i);
            if (item.artwork.isEmpty()) requestArtistFallback(item);
            else if (item.cover == null) item.cover = artwork(item.artwork);
        }
    }

    // Artists without a catalog photo borrow their first album cover; the album list it
    // reads is the same cached list opening the artist shows.
    private void requestArtistFallback(Item item) {
        if (!"library-artists".equals(item.type) || artistFallback.containsKey(item.id)) return;
        Long failed = failedCovers.get("artist:" + item.id);
        if (failed != null && android.os.SystemClock.uptimeMillis() - failed < 60_000) return;
        if (!artistLookups.add(item.id)) return;
        artworkWorker.execute(() -> {
            try {
                String path = artistAlbumsPath(item.id);
                CachedList albums = listCache.get(path);
                if (albums == null) albums = readDisk(path);
                if (albums != null) listCache.put(path, albums);
                else albums = download(path);
                String url = "";
                for (Item album : albums.items)
                    if (album.artwork.startsWith("https://")) { url = album.artwork; break; }
                artistFallback.put(item.id, url);
                if (url.isEmpty()) return;
                item.artwork = url;
                for (Item shown : items)
                    if (shown.id.equals(item.id) && shown.artwork.isEmpty()) shown.artwork = url;
                android.graphics.Bitmap cover = artwork(url);
                if (cover != null) {
                    for (Item shown : items) if (url.equals(shown.artwork)) shown.cover = cover;
                    ++version;
                }
            } catch (Exception error) {
                failedCovers.put("artist:" + item.id, android.os.SystemClock.uptimeMillis());
                android.util.Log.w("VirtualCOMAND", "Artist cover fallback failed", error);
            } finally {
                artistLookups.remove(item.id);
            }
        });
    }

    private android.graphics.Bitmap artwork(String url) {
        if (url == null || !url.startsWith("https://")) return null;
        android.graphics.Bitmap cached = covers.get(url);
        if (cached != null) return cached;
        Long failed = failedCovers.get(url);
        if (failed != null && android.os.SystemClock.uptimeMillis() - failed < 60_000) return null;
        if (coversInFlight.add(url)) artworkWorker.execute(() -> loadArtwork(url));
        return null;
    }

    private void loadArtwork(String url) {
        try {
            java.net.HttpURLConnection connection = (java.net.HttpURLConnection)
                new java.net.URL(url).openConnection();
            connection.setConnectTimeout(5000); connection.setReadTimeout(5000);
            try (java.io.InputStream input = connection.getInputStream()) {
                android.graphics.Bitmap bitmap = android.graphics.BitmapFactory.decodeStream(input);
                if (bitmap == null) throw new java.io.IOException("Undecodable artwork");
                covers.put(url, bitmap);
                failedCovers.remove(url);
                for (Item item : items)
                    if (item.cover == null && url.equals(item.artwork)) item.cover = bitmap;
                ++version;
            } finally { connection.disconnect(); }
        } catch (Exception error) {
            failedCovers.put(url, android.os.SystemClock.uptimeMillis());
        } finally {
            coversInFlight.remove(url);
        }
    }

    android.graphics.Bitmap nowCover() { return artwork(nowArtwork); }

    private void ensurePlayer() {
        if (player == null) {
            System.loadLibrary("c++_shared");
            System.loadLibrary("appleMusicSDK");
            player = MediaPlayerControllerFactory.createLocalController(activity, main, tokens);
        }
    }

    // Queue the whole visible track list so previous/next have neighbours to skip to.
    private void play(Item item) {
        pendingSeekMs = -1;
        try {
            ensurePlayer();
            ArrayList<String> ids = new ArrayList<>();
            int start = 0;
            for (Item track : items) {
                if (!track.type.endsWith("songs")) continue;
                if (track == item) start = ids.size();
                ids.add(track.id);
            }
            if (!item.type.endsWith("songs") || ids.isEmpty()) {
                ids.clear(); ids.add(item.id); start = 0;
            }
            LibraryPlaybackQueueItemProvider.Builder builder =
                new LibraryPlaybackQueueItemProvider.Builder();
            builder.items(MediaItemType.SONG, ids.toArray(new String[0]));
            builder.startItemIndex(start);
            player.prepare(builder.build(), true);
            nowTitle = item.title; nowArtwork = item.artwork; playing = true; ++version;
        } catch (RuntimeException | LinkageError error) {
            status = "Apple Music playback failed"; ++version;
            android.util.Log.e("VirtualCOMAND", "MusicKit playback failed", error);
        }
    }

    private void togglePlayback() {
        if (player == null) return;
        if (pendingSeekMs >= 0) { commitPendingSeek(); return; }
        if (playing) player.pause(); else player.play();
        playing = !playing; ++version;
    }

    private void skip(int direction) {
        pendingSeekMs = -1;
        if (player == null) return;
        if (direction > 0 && player.canSkipToNextItem()) player.skipToNextItem();
        if (direction < 0) {
            if (player.canSkipToPreviousItem()) player.skipToPreviousItem();
            else if (player.canSeek()) player.seekToPosition(0);
        }
        ++version;
    }

    void pump() {
        if (pendingSeekMs >= 0 &&
            android.os.SystemClock.uptimeMillis() - lastSeekInputMs >= SEEK_SETTLE_MS)
            commitPendingSeek();
        if (pendingSeekMs >= 0) return;
        if (player == null || android.os.SystemClock.uptimeMillis()-lastPump < 250) return;
        lastPump = android.os.SystemClock.uptimeMillis();
        try {
            boolean nextPlaying = player.getPlaybackState() == PlaybackState.PLAYING;
            long duration = player.getDuration();
            int nextProgress = duration > 0 ? (int)Math.max(0,
                Math.min(1000, player.getCurrentPosition() * 1000 / duration)) : 0;
            com.apple.android.music.playback.model.PlayerQueueItem current = player.getCurrentItem();
            com.apple.android.music.playback.model.PlayerMediaItem media =
                current == null ? null : current.getItem();
            String nextTitle = media == null ? nowTitle : media.getTitle();
            if (nextTitle == null) nextTitle = nowTitle;
            String nextArtwork = media == null ? null : media.getArtworkUrl(300, 300);
            if (nextArtwork == null || !nextArtwork.startsWith("https://")) {
                nextArtwork = nowArtwork;
                if (!nextTitle.equals(nowTitle))
                    for (Item item : items)
                        if (nextTitle.equals(item.title)) { nextArtwork = item.artwork; break; }
            }
            if (nextPlaying != playing || nextProgress != progress ||
                !nextTitle.equals(nowTitle) || !java.util.Objects.equals(nextArtwork, nowArtwork)) {
                playing = nextPlaying; progress = nextProgress; nowTitle = nextTitle;
                nowArtwork = nextArtwork; ++version;
            }
        } catch (RuntimeException error) {
            android.util.Log.w("VirtualCOMAND", "MusicKit player state unavailable", error);
        }
    }

    // Seek input only moves a pending target; the player seeks and resumes once
    // input settles, so turning does not reload the stream for every step.
    private void seek(long delta) {
        if (player == null || !player.canSeek()) return;
        long duration = player.getDuration();
        long base = pendingSeekMs >= 0 ? pendingSeekMs : player.getCurrentPosition();
        long target = Math.max(0, base + delta);
        // Seeking onto the end would finish the track and advance the queue.
        if (duration > 0) target = Math.min(Math.max(0, duration - SEEK_END_GUARD_MS), target);
        pendingSeekMs = target;
        lastSeekInputMs = android.os.SystemClock.uptimeMillis();
        if (duration > 0) progress = (int)Math.min(1000, target * 1000 / duration);
        ++version;
    }

    private void commitPendingSeek() {
        if (pendingSeekMs < 0 || player == null) return;
        long target = pendingSeekMs;
        pendingSeekMs = -1;
        player.seekToPosition(target);
        player.play();
        playing = true; ++version;
    }

    void destroy() {
        worker.shutdownNow();
        artworkWorker.shutdownNow();
        if (player != null) { player.release(); player = null; }
    }
}
