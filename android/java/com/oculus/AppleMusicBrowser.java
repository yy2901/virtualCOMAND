package com.oculus;

import android.app.Activity;
import android.app.Presentation;
import android.graphics.SurfaceTexture;
import android.hardware.display.DisplayManager;
import android.hardware.display.VirtualDisplay;
import android.os.Handler;
import android.os.Looper;
import android.view.Surface;
import android.view.View;
import android.webkit.CookieManager;
import android.webkit.WebChromeClient;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import org.json.JSONArray;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;

/** Web tab (Google Labs Flow TV) WebView composed by Android into a GPU SurfaceTexture. */
final class AppleMusicBrowser {
    // Fills the panel below the tab bar at roughly the headset's native pixel density.
    // Must match kWebWidth/kWebHeight in XrPassthrough.cpp. DPI keeps a 1024px CSS layout.
    static final int WIDTH = 1920, HEIGHT = 1056, CSS_WIDTH = 1024;
    private static final float[] IDENTITY = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    private static final String URL = "https://labs.google/flow/tv/channels";
    private static final String HOST = "labs.google";
    private static final String PREFS = "apple_music_browser";
    private final Activity activity;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final AtomicInteger requestedTab = new AtomicInteger(-1);
    private final AtomicBoolean frameAvailable = new AtomicBoolean(false);
    private WebView web;
    private volatile SurfaceTexture surfaceTexture;
    private volatile Surface surface;
    private VirtualDisplay virtualDisplay;
    private Presentation presentation;
    private volatile int version;
    private volatile int focusIndex = 1; // 0/1 are the native tabs; page elements start at 2.
    private volatile int focusX, focusY, focusW, focusH;
    private volatile boolean active;
    // True when the surface belongs to an OpenXR compositor layer instead of a GL texture.
    private volatile boolean layerSurface;
    private volatile boolean contentVisible;
    private volatile String status = "Opening Flow TV";

    AppleMusicBrowser(Activity activity) { this.activity = activity; }

    int version() { return version; }
    int focusIndex() { return focusIndex; }
    int focusX() { return focusX; }
    int focusY() { return focusY; }
    int focusW() { return focusW; }
    int focusH() { return focusH; }
    String status() { return status; }
    int consumeRequestedTab() { return requestedTab.getAndSet(-1); }

    // Called from the OpenXR GL thread after the external texture is created.
    void attachTexture(int textureName) {
        if (surfaceTexture != null || surface != null) return;
        surfaceTexture = new SurfaceTexture(textureName);
        surfaceTexture.setDefaultBufferSize(WIDTH, HEIGHT);
        surfaceTexture.setOnFrameAvailableListener(
            ignored -> frameAvailable.set(true), ui);
        surface = new Surface(surfaceTexture);
        if (active) ui.post(this::create);
    }

    // Surface from an OpenXR Android surface swapchain, composited directly by the runtime.
    void attachSurface(Surface layer) {
        if (surface != null || layer == null) return;
        layerSurface = true;
        surface = layer;
        if (active) ui.post(this::create);
    }

    // Called only on the GL thread with its EGL context current.
    float[] updateTexture() {
        if (layerSurface) return contentVisible ? IDENTITY : null;
        SurfaceTexture texture = surfaceTexture;
        if (texture == null || !frameAvailable.getAndSet(false)) return null;
        try {
            texture.updateTexImage();
            float[] transform = new float[16];
            texture.getTransformMatrix(transform);
            return transform;
        } catch (RuntimeException error) {
            android.util.Log.w("VirtualCOMAND", "Web texture update failed", error);
            return null;
        }
    }

    void setActive(boolean value) {
        active = value;
        if (value) ui.post(() -> {
            if (web == null && surface != null) create();
            else if (web != null) web.onResume();
        });
        else ui.post(() -> { if (web != null) web.onPause(); });
    }

    private void create() {
        if (web != null || surface == null) return;
        DisplayManager displayManager =
            (DisplayManager) activity.getSystemService(Activity.DISPLAY_SERVICE);
        try {
            virtualDisplay = displayManager.createVirtualDisplay(
                "COMAND Web", WIDTH, HEIGHT,
                android.util.DisplayMetrics.DENSITY_DEFAULT * WIDTH / CSS_WIDTH,
                surface, DisplayManager.VIRTUAL_DISPLAY_FLAG_PRESENTATION |
                         DisplayManager.VIRTUAL_DISPLAY_FLAG_OWN_CONTENT_ONLY);
        } catch (RuntimeException error) {
            android.util.Log.e("VirtualCOMAND", "Virtual display unavailable", error);
        }
        if (virtualDisplay == null) {
            status = "Browser display unavailable";
            ++version;
            return;
        }
        try {
            presentation = new Presentation(activity, virtualDisplay.getDisplay());
            CookieManager cookies = CookieManager.getInstance();
            cookies.setAcceptCookie(true);
            web = new WebView(presentation.getContext());
            web.setLayerType(View.LAYER_TYPE_HARDWARE, null);
            web.setFocusable(true);
            web.setFocusableInTouchMode(true);
        } catch (RuntimeException error) {
            android.util.Log.e("VirtualCOMAND", "WebView display creation failed", error);
            status = "Browser unavailable";
            ++version;
            virtualDisplay.release();
            virtualDisplay = null;
            return;
        }
        WebSettings settings = web.getSettings();
        settings.setJavaScriptEnabled(true);
        settings.setDomStorageEnabled(true);
        settings.setUseWideViewPort(true);
        settings.setLoadWithOverviewMode(false);
        settings.setMediaPlaybackRequiresUserGesture(true);
        settings.setSupportZoom(false);
        CookieManager.getInstance().setAcceptThirdPartyCookies(web, true);
        web.setWebViewClient(new WebViewClient() {
            @Override public void onPageStarted(WebView view, String url, android.graphics.Bitmap icon) {
                status = "Loading";
                focusIndex = 1;
                ++version;
            }
            @Override public void onPageCommitVisible(WebView view, String url) {
                contentVisible = true;
            }
            @Override public void onPageFinished(WebView view, String url) {
                contentVisible = true;
                status = "";
                ++version;
                CookieManager.getInstance().flush();
                android.net.Uri page = android.net.Uri.parse(url);
                if ("https".equals(page.getScheme()) &&
                    HOST.equals(page.getHost())) {
                    activity.getSharedPreferences(PREFS, Activity.MODE_PRIVATE).edit()
                        .putString("last_page",
                            page.buildUpon().clearQuery().fragment(null).build().toString())
                        .apply();
                }
            }
            @Override public void onReceivedError(WebView view,
                    android.webkit.WebResourceRequest request,
                    android.webkit.WebResourceError error) {
                if (request.isForMainFrame()) {
                    status = "Page unavailable";
                    ++version;
                }
            }
        });
        web.setWebChromeClient(new WebChromeClient());
        try {
            // Same corner radius as the Library panel; the corners stay transparent.
            final float radius = MusicPanelRenderer.CORNER * WIDTH / (MusicPanelRenderer.WIDTH / 2f);
            android.widget.FrameLayout frame = new android.widget.FrameLayout(presentation.getContext());
            frame.setOutlineProvider(new android.view.ViewOutlineProvider() {
                @Override public void getOutline(View view, android.graphics.Outline outline) {
                    outline.setRoundRect(0, 0, view.getWidth(), view.getHeight(), radius);
                }
            });
            frame.setClipToOutline(true);
            frame.addView(web, new android.widget.FrameLayout.LayoutParams(
                android.view.ViewGroup.LayoutParams.MATCH_PARENT,
                android.view.ViewGroup.LayoutParams.MATCH_PARENT));
            android.view.Window window = presentation.getWindow();
            if (window != null) {
                window.setFormat(android.graphics.PixelFormat.TRANSLUCENT);
                window.setBackgroundDrawable(
                    new android.graphics.drawable.ColorDrawable(android.graphics.Color.TRANSPARENT));
            }
            presentation.setContentView(frame);
            presentation.show();
        } catch (RuntimeException error) {
            android.util.Log.e("VirtualCOMAND", "WebView presentation failed", error);
            status = "Browser unavailable";
            ++version;
            web.destroy(); web = null;
            presentation.dismiss(); presentation = null;
            virtualDisplay.release(); virtualDisplay = null;
            return;
        }
        String saved = activity.getSharedPreferences(PREFS, Activity.MODE_PRIVATE)
            .getString("last_page", URL);
        web.loadUrl(saved.startsWith(URL) ? saved : URL);
    }

    void navigate(int kind, int dx, int dy) {
        ui.post(() -> {
            if (web == null) return;
            // Tab pill rects in CSS pixels relative to the page, which starts at MAIN_TOP.
            float css = (float) CSS_WIDTH / (MusicPanelRenderer.WIDTH / 2f);
            String tabs = String.format(java.util.Locale.US,
                "{x:j===0?%.1f:%.1f,y:%.1f,width:%.1f,height:%.1f}",
                MusicPanelRenderer.TAB_X[0] * css, MusicPanelRenderer.TAB_X[1] * css,
                (MusicPanelRenderer.TAB_Y - MusicPanelRenderer.MAIN_TOP) * css,
                MusicPanelRenderer.TAB_W * css, MusicPanelRenderer.TAB_H * css);
            // DOM is queried each time so dynamic pages can replace their content.
            String script = "(function(){"
                + "let all=[];function scan(root){for(let e of root.querySelectorAll('a[href],button,input,select,textarea,[tabindex],[role=button]')){"
                + "let r=e.getBoundingClientRect(),s=getComputedStyle(e);"
                + "if(r.width>3&&r.height>3&&s.visibility!=='hidden'&&s.display!=='none'&&e.tabIndex!==-1)all.push(e);"
                + "if(e.shadowRoot)scan(e.shadowRoot);}}scan(document);all=all.slice(0,250);"
                + "let n=all.length+2,i=Math.max(0,Math.min(n-1,window.__comandFocusIndex??1));"
                + "function rect(j){if(j<2)return " + tabs + ";"
                + "return all[j-2].getBoundingClientRect();}"
                + "let kind=" + kind + ",dx=" + dx + ",dy=" + dy + ";"
                + "if(kind===0)i=Math.max(0,Math.min(n-1,i+dx));"
                + "if(kind===1){let a=rect(i),ax=a.x+a.width/2,ay=a.y+a.height/2,best=-1,score=1e12;"
                + "for(let j=0;j<n;j++){if(j===i)continue;let b=rect(j),vx=b.x+b.width/2-ax,vy=b.y+b.height/2-ay;"
                + "let along=vx*dx+vy*dy,cross=Math.abs(vx*dy-vy*dx);"
                + "if(along<=3||cross>along*2.2)continue;let s=along+cross*2;if(s<score){score=s;best=j;}}"
                + "if(best<0&&dy<0&&i>=2)best=1;if(best<0&&dy>0&&i<2&&n>2)best=2;"
                + "if(best>=0)i=best;}"
                + "let action=-1;if(kind===2){if(i<2)action=i;else {let e=all[i-2];e.focus();e.click();"
                + "if(e.matches('input,textarea,[contenteditable=true]'))action=2;}}"
                + "if(window.__comandOutline){window.__comandOutline.style.outline='';window.__comandOutline=null;}"
                + "if(i>=2){let e=all[i-2];if(kind!==2){e.focus({preventScroll:true});e.scrollIntoView({block:'nearest',inline:'nearest'});}"
                + "e.style.outline='3px solid #bde6ff';e.style.outlineOffset='2px';window.__comandOutline=e;}"
                + "window.__comandFocusIndex=i;let r=rect(i),sx=innerWidth?1280/innerWidth:1,sy=innerHeight?704/innerHeight:1;"
                + "return [i,Math.round(r.x*sx),Math.round(r.y*sy),Math.round(r.width*sx),Math.round(r.height*sy),action];"
                + "})()";
            web.evaluateJavascript(script, result -> {
                try {
                    JSONArray values = new JSONArray(result);
                    int previousFocus = focusIndex;
                    focusIndex = values.getInt(0);
                    focusX = values.getInt(1); focusY = values.getInt(2);
                    focusW = values.getInt(3); focusH = values.getInt(4);
                    int action = values.getInt(5);
                    if (action == 0 || action == 1) requestedTab.set(action);
                    if (action == 2) {
                        web.requestFocus();
                        android.view.inputmethod.InputMethodManager keyboard =
                            (android.view.inputmethod.InputMethodManager)
                                activity.getSystemService(Activity.INPUT_METHOD_SERVICE);
                        if (keyboard != null) keyboard.showSoftInput(
                            web, android.view.inputmethod.InputMethodManager.SHOW_IMPLICIT);
                    }
                    if (previousFocus < 2 || focusIndex < 2) ++version;
                } catch (Exception error) {
                    android.util.Log.w("VirtualCOMAND", "Browser focus update failed", error);
                }
            });
        });
    }

    void flush() { ui.post(() -> CookieManager.getInstance().flush()); }
    void destroy() {
        ui.post(() -> {
            active = false;
            if (web != null) { web.destroy(); web = null; }
            if (presentation != null) { presentation.dismiss(); presentation = null; }
            if (virtualDisplay != null) { virtualDisplay.release(); virtualDisplay = null; }
            if (surface != null && !layerSurface) surface.release();
            surface = null;
            if (surfaceTexture != null) { surfaceTexture.release(); surfaceTexture = null; }
        });
    }
}
