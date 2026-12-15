package com.oculus;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;

/** Monochrome glass UI drawn into the OpenXR panel texture. */
final class MusicPanelRenderer {
    static final int WIDTH = 1280, HEIGHT = 800;
    private Bitmap bitmap; // CPU fallback only, until the GPU surface exists.
    private Canvas canvas;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private final android.graphics.Camera camera = new android.graphics.Camera();
    private final android.graphics.Matrix coverMatrix = new android.graphics.Matrix();
    private final java.util.concurrent.atomic.AtomicBoolean frameAvailable =
        new java.util.concurrent.atomic.AtomicBoolean();
    private volatile android.graphics.SurfaceTexture surfaceTexture;
    private volatile android.view.Surface surface;
    private final AppleMusicBrowser browser;
    private final AppleMusicSdk musicKit;
    private int renderedBrowserVersion = -1;
    private int renderedSdkVersion = -1;
    private final Typeface regular, bold;
    private final Bitmap[] covers = new Bitmap[MusicLibrary.ALBUMS.length];
    private float displayFocus = 0, intro = 0;
    private float kitDisplayFocus = 0, frameDt = 0.016f;
    private float glow = 0;
    private int oldSection = -1, oldLevel = -1, oldFocus = -1, oldTab = -1;
    private int fadingSection = -1;
    private long glowStartNanos = 0;
    private long lastNanos = 0;
    private boolean animating = true;

    MusicPanelRenderer(Context context, AppleMusicBrowser browser, AppleMusicSdk musicKit) {
        this.browser = browser;
        this.musicKit = musicKit;
        Typeface font;
        try { font = Typeface.createFromAsset(context.getAssets(), "fonts/WorkSans-Regular.ttf"); }
        catch (RuntimeException missing) { font = Typeface.create("sans-serif", Typeface.NORMAL); }
        regular = font;
        bold = Typeface.create(font, Typeface.BOLD);
        for (int i=0; i<covers.length; ++i) {
            try (java.io.InputStream stream = context.getAssets().open("covers/" + i + ".jpg")) {
                covers[i] = android.graphics.BitmapFactory.decodeStream(stream);
            } catch (java.io.IOException ignored) { }
        }
    }

    // Called on the OpenXR GL thread after the external texture is created.
    void attachTexture(int textureName) {
        if (surfaceTexture != null) return;
        android.graphics.SurfaceTexture texture = new android.graphics.SurfaceTexture(textureName);
        texture.setDefaultBufferSize(WIDTH, HEIGHT);
        texture.setOnFrameAvailableListener(ignored -> frameAvailable.set(true),
            new android.os.Handler(android.os.Looper.getMainLooper()));
        surfaceTexture = texture;
        surface = new android.view.Surface(texture);
        renderedSdkVersion = renderedBrowserVersion = -1;
        animating = true;
    }

    // Called on the GL thread with its EGL context current.
    float[] updateTexture() {
        android.graphics.SurfaceTexture texture = surfaceTexture;
        if (texture == null || !frameAvailable.getAndSet(false)) return null;
        try {
            texture.updateTexImage();
            float[] transform = new float[16];
            texture.getTransformMatrix(transform);
            return transform;
        } catch (RuntimeException error) {
            android.util.Log.w("VirtualCOMAND", "Panel texture update failed", error);
            return null;
        }
    }

    void destroy() {
        android.view.Surface current = surface;
        surface = null;
        if (current != null) current.release();
        if (surfaceTexture != null) { surfaceTexture.release(); surfaceTexture = null; }
    }

    boolean isAnimating() {
        return animating || browser.version() != renderedBrowserVersion && oldTab == 1 ||
            musicKit.version() != renderedSdkVersion && oldTab == 0;
    }
    private static int gray(int value) { return Color.rgb(value, value, value); }

    private void box(float x, float y, float w, float h, float r, int color) {
        paint.setShader(null); paint.setStyle(Paint.Style.FILL); paint.setColor(color);
        canvas.drawRoundRect(new RectF(x, y, x+w, y+h), r, r, paint);
    }

    private void glass(float x, float y, float w, float h, float r, boolean active) {
        RectF area = new RectF(x, y, x+w, y+h);
        paint.setStyle(Paint.Style.FILL);
        paint.setShader(new LinearGradient(x, y, x, y+h,
            active ? 0xff303946 : 0xff18212a,
            active ? 0xff151c25 : 0xff10161d, Shader.TileMode.CLAMP));
        canvas.drawRoundRect(area, r, r, paint);
        paint.setShader(null); paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(active ? 2.0f : 0.7f);
        paint.setColor(active ? 0xffeaf7ff : 0xff46525e);
        if (active) {
            paint.setShadowLayer(9 + glow*9, 0, 0, 0xb0a9dfff);
        }
        canvas.drawRoundRect(area, r, r, paint);
        paint.clearShadowLayer();
        paint.setStyle(Paint.Style.FILL);
        if (active) box(x+4, y+4, w-8, Math.max(3, h*0.16f), r-3, 0x24ffffff);
    }

    private void text(String value, float x, float y, float size,
                      int color, boolean heavy, float maxWidth) {
        paint.setShader(null); paint.setStyle(Paint.Style.FILL);
        paint.setTypeface(heavy ? bold : regular); paint.setTextSize(size);
        paint.setColor(color);
        String line = value;
        while (line.length() > 2 && paint.measureText(line) > maxWidth)
            line = line.substring(0, line.length()-2) + "…";
        canvas.drawText(line, x, y, paint);
    }

    private void cover(int id, float centerX, float y, float size, boolean active) {
        MusicLibrary.Album album = MusicLibrary.ALBUMS[id];
        float x = centerX-size/2;
        if (active) box(x-5,y-5,size+10,size+10,13,
            Color.argb((int)(35+glow*55),190,225,255));
        box(x+6, y+8, size, size, 9, 0xaa000000);
        Path clip = new Path();
        clip.addRoundRect(new RectF(x, y, x+size, y+size), 9, 9, Path.Direction.CW);
        canvas.save(); canvas.clipPath(clip);
        if (covers[id] != null) {
            paint.setShader(null); paint.setColor(Color.WHITE); paint.setStyle(Paint.Style.FILL);
            canvas.drawBitmap(covers[id], null, new RectF(x,y,x+size,y+size), paint);
        } else box(x,y,size,size,9,album.bottomColor);
        canvas.restore();
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(active ? 3 : 1);
        paint.setColor(active ? Color.WHITE : 0xffabb6c0);
        if (active) paint.setShadowLayer(5+glow*11,0,0,0xffa8dcff);
        canvas.drawRoundRect(new RectF(x,y,x+size,y+size),9,9,paint);
        paint.clearShadowLayer();
        paint.setStyle(Paint.Style.FILL);
    }

    private static final float FLOW_CENTER = 396, FLOW_TOP = 100, FLOW_SIZE = 148;

    /**
     * Cover-flow transform for a cover at {@code offset} from the focus: side covers turn
     * up to 62 degrees towards the centre and recede in depth. Leaves the canvas saved;
     * draw the cover centred at x = 0, then call sideShade() and canvas.restore().
     */
    private void perspective(float offset) {
        float clamped=Math.max(-1,Math.min(1,offset)), distance=Math.abs(offset);
        float x=FLOW_CENTER+(distance<=1 ? offset*96 :
            Math.signum(offset)*(96+(distance-1)*44));
        float pivotY=FLOW_TOP+FLOW_SIZE/2;
        camera.save();
        camera.translate(0,0,Math.min(1,distance)*80);
        camera.rotateY(-clamped*62);
        camera.getMatrix(coverMatrix);
        camera.restore();
        coverMatrix.preTranslate(0,-pivotY);
        coverMatrix.postTranslate(x,pivotY);
        canvas.save();
        canvas.concat(coverMatrix);
    }

    private void sideShade(float offset, boolean focused) {
        int alpha=(int)(Math.min(1,Math.abs(offset))*110)+(focused?0:70);
        if (alpha>0) box(-FLOW_SIZE/2,FLOW_TOP,FLOW_SIZE,FLOW_SIZE,0,
            Color.argb(Math.min(200,alpha),0,0,0));
    }

    // Square highlight for the focused cover; other covers stay borderless.
    private void focusBorder() {
        float x=-FLOW_SIZE/2;
        paint.setShader(null); paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(3); paint.setColor(Color.WHITE);
        paint.setShadowLayer(5+glow*11,0,0,0xffa8dcff);
        canvas.drawRect(x,FLOW_TOP,x+FLOW_SIZE,FLOW_TOP+FLOW_SIZE,paint);
        paint.clearShadowLayer();
        paint.setStyle(Paint.Style.FILL);
    }

    // Square, borderless cover-flow face.
    private void flowCover(Bitmap image, String label, float centerX, float y, float size) {
        float x=centerX-size/2;
        if (image!=null) {
            paint.setShader(null); paint.setColor(Color.WHITE); paint.setStyle(Paint.Style.FILL);
            canvas.drawBitmap(image,null,new RectF(x,y,x+size,y+size),paint);
        } else {
            box(x,y,size,size,0,0xff324252);
            String initial=label==null||label.isEmpty()?"♪":label.substring(0,1).toUpperCase();
            paint.setTextAlign(Paint.Align.CENTER);
            text(initial,centerX,y+size*0.62f,size*0.38f,0xffc5d3df,true,size);
            paint.setTextAlign(Paint.Align.LEFT);
        }
    }

    private void navigation(int section, int sidebarFocus) {
        box(12,53,140,235,16,0xff10161e);
        text("LIBRARY",26,80,11,gray(185),true,110);
        for (int i=0; i<3; ++i) {
            int y=93+i*60;
            if (i==sidebarFocus) glass(21,y,122,49,11,true);
            else box(21,y,122,49,11,i==section?0xff293746:0xff17202a);
            text(MusicLibrary.SECTIONS[i],32,y+30,14,
                i==section||i==sidebarFocus?Color.WHITE:gray(176),
                i==section||i==sidebarFocus,102);
        }
    }

    private void albums(int section, int artist, int focus) {
        String heading=section==0?"MIX 01":section==2?
            MusicLibrary.ARTISTS[Math.max(0,Math.min(2,artist))]:"Albums";
        if (section==2) {
            if (focus==0) glass(175,60,91,28,8,true);
            text("‹ Artists",184,79,12,Color.WHITE,focus==0,78);
            text(heading,282,82,20,Color.WHITE,true,320);
        } else text(heading,175,82,21,Color.WHITE,true,350);
        canvas.save(); canvas.clipRect(166,94,631,258);
        int count=section==2?(artist==0?6:artist==1?2:1):9;
        int coverFocus=focus-(section==2?1:0);
        for (int distance=count; distance>=0; --distance) {
            for (int i=0; i<count; ++i) {
                float offset=i-displayFocus, depth=Math.min(2.4f,Math.abs(offset));
                if (Math.round(Math.abs(offset))!=distance || depth>2.3f) continue;
                perspective(offset);
                cover(MusicLibrary.albumIndex(section,i,artist),0,FLOW_TOP,FLOW_SIZE,i==coverFocus);
                sideShade(offset,true);
                canvas.restore();
            }
        }
        canvas.restore();
        int albumId=MusicLibrary.albumIndex(section,coverFocus,artist);
        if (albumId>=0) {
            MusicLibrary.Album album=MusicLibrary.ALBUMS[albumId];
            text(album.title,176,279,17,Color.WHITE,true,300);
            text(album.artist+"  ·  "+album.year,478,279,11,gray(183),false,139);
        }
    }

    private void tracks(int albumId, int focus) {
        MusicLibrary.Album album=MusicLibrary.ALBUMS[Math.max(0,Math.min(MusicLibrary.ALBUMS.length-1,albumId))];
        text(album.title,177,82,20,Color.WHITE,true,340);
        cover(Math.max(0,Math.min(MusicLibrary.ALBUMS.length-1,albumId)),585,57,50,false);
        int start=Math.max(0,focus-3);
        start=Math.min(start,Math.max(0,album.tracks.length+1-5));
        for (int row=0; row<5; ++row) {
            int index=start+row;
            if (index>album.tracks.length) break;
            int y=94+row*37;
            if(index==focus) glass(176,y,444,33,9,true);
            else box(176,y,444,33,9,0xff18212a);
            text(index==0?"‹":String.format(java.util.Locale.US,"%02d",index),
                191,y+22,13,gray(230),true,30);
            text(index==0?"Back to albums":album.tracks[index-1],
                232,y+22,13,Color.WHITE,index==focus,365);
        }
    }

    private void artists(int focus) {
        text("Artists",175,82,21,Color.WHITE,true,300);
        for (int i=0; i<3; ++i) {
            int y=106+i*53;
            if(i==focus) glass(176,y,444,44,12,true);
            else box(176,y,444,44,12,0xff18212a);
            text(MusicLibrary.ARTISTS[i],193,y+28,16,Color.WHITE,i==focus,380);
        }
    }

    private void nowPlaying(int albumId, int trackId, int progress, boolean playing,
                            boolean selected) {
        if (selected) glass(12,302,616,86,16,true);
        else box(12,302,616,86,16,0xff151d26);
        text("NOW PLAYING",29,326,11,gray(181),true,150);
        if (albumId<0 || trackId<0) {
            text("Choose a track",30,362,17,Color.WHITE,true,250);
            return;
        }
        MusicLibrary.Album album=MusicLibrary.ALBUMS[albumId];
        cover(albumId,110,314,62,false);
        text(album.tracks[Math.min(trackId,album.tracks.length-1)],
            159,343,17,Color.WHITE,true,273);
        text(album.artist,160,363,12,gray(183),false,230);
        box(160,375,327,3,1,0xff53606c);
        box(160,375,327*Math.max(0,Math.min(1000,progress))/1000f,3,1,0xffeaf7ff);
        if (selected) glass(531,317,75,55,14,true);
        text(playing?"Ⅱ":"▶",555,352,23,Color.WHITE,true,40);
    }

    private void musicKitPanel() {
        box(12,53,140,235,16,0xff10161e);
        int region=musicKit.region();
        int sideFocus=region==AppleMusicSdk.SIDEBAR?musicKit.sidebarFocus():-1;
        boolean contentFocus=region==AppleMusicSdk.CENTER;
        for (int i=0; i<AppleMusicSdk.SECTIONS.length; ++i) {
            int y=66+i*53;
            if (sideFocus==i) glass(20,y,124,43,10,true);
            else box(20,y,124,43,10,musicKit.section()==i?0xff2b3a4a:0xff192430);
            text(AppleMusicSdk.SECTIONS[i],28,y+28,13,Color.WHITE,
                musicKit.section()==i||sideFocus==i,110);
        }
        box(164,53,464,235,17,0xff111922);
        if (!musicKit.connected()) {
            text(musicKit.status(),190,127,17,Color.WHITE,true,410);
            glass(206,158,366,65,14,true);
            text("CONNECT APPLE MUSIC",230,198,20,Color.WHITE,true,330);
        } else {
            java.util.List<AppleMusicSdk.Item> entries=musicKit.items();
            int focus=musicKit.focus(), level=musicKit.level();
            {
                boolean backFocused=contentFocus && musicKit.backFocus();
                float headingX=175;
                if (level>0) {
                    if (backFocused) glass(175,60,91,28,8,true);
                    else box(175,60,91,28,8,0xff1a2633);
                    text("‹ Back",188,79,12,Color.WHITE,backFocused,72);
                    headingX=280;
                }
                text(musicKit.heading(),headingX,82,20,Color.WHITE,true,610-headingX);
                if (Math.abs(focus-kitDisplayFocus)>3) kitDisplayFocus=focus;
                kitDisplayFocus+=(focus-kitDisplayFocus)*Math.min(1,frameDt*13);
                if (Math.abs(focus-kitDisplayFocus)>0.012f) animating=true;
                else kitDisplayFocus=focus;
                canvas.save(); canvas.clipRect(166,94,626,258);
                for (int distance=3; distance>=0; --distance) {
                    for (int i=Math.max(0,focus-4); i<Math.min(entries.size(),focus+5); ++i) {
                        float offset=i-kitDisplayFocus, depth=Math.min(2.4f,Math.abs(offset));
                        if (Math.round(Math.abs(offset))!=distance || depth>2.3f) continue;
                        AppleMusicSdk.Item item=entries.get(i);
                        perspective(offset);
                        flowCover(item.cover,item.title,0,FLOW_TOP,FLOW_SIZE);
                        sideShade(offset,contentFocus && !musicKit.backFocus());
                        if (contentFocus && !musicKit.backFocus() && i==focus) focusBorder();
                        canvas.restore();
                    }
                }
                canvas.restore();
                if (!entries.isEmpty() && focus<entries.size()) {
                    AppleMusicSdk.Item item=entries.get(focus);
                    text(item.title,176,279,17,Color.WHITE,true,item.subtitle.isEmpty()?430:290);
                    if (!item.subtitle.isEmpty())
                        text(item.subtitle,478,279,11,gray(183),false,139);
                } else if (!musicKit.status().isEmpty())
                    text(musicKit.status(),184,180,15,0xffbdcdd8,false,426);
            }
        }
        // Locked Now Playing highlights the panel only; a tap unlocks the transport.
        boolean nowLocked=region==AppleMusicSdk.NOW && !musicKit.nowEngaged();
        if (region==AppleMusicSdk.NOW) glass(12,302,616,86,16,true);
        else box(12,302,616,86,16,0xff151f2b);
        android.graphics.Bitmap nowCover=musicKit.nowCover();
        if (nowCover!=null) {
            Path clip=new Path();
            clip.addRoundRect(new RectF(24,312,90,378),8,8,Path.Direction.CW);
            canvas.save(); canvas.clipPath(clip);
            paint.setShader(null); paint.setColor(Color.WHITE);
            canvas.drawBitmap(nowCover,null,new RectF(24,312,90,378),paint);
            canvas.restore();
        } else box(24,312,66,66,8,0xff324252);
        text(nowLocked?"NOW PLAYING  \u00b7  TAP TO CONTROL":"NOW PLAYING",
            104,328,11,0xff9db0c0,true,340);
        text(musicKit.nowTitle(),104,358,18,Color.WHITE,true,340);
        box(104,372,340,3,1,0xff53606c);
        box(104,372,340*musicKit.progress()/1000f,3,1,
            region==AppleMusicSdk.NOW && !nowLocked ? 0xff5ee4d2 : 0xffeaf7ff);
        for (int i=0;i<3;++i) {
            float x=458+i*56;
            if (region==AppleMusicSdk.NOW && !nowLocked && musicKit.nowButton()==i)
                glass(x,317,50,55,12,true);
            else box(x,317,50,55,12,0xff1c2834);
            transportIcon(i,x+25,344.5f,musicKit.playing());
        }
        renderedSdkVersion=musicKit.version();
    }

    private void transportIcon(int button, float cx, float cy, boolean playing) {
        paint.setShader(null); paint.setStyle(Paint.Style.FILL); paint.setColor(Color.WHITE);
        if (button==1) {
            if (playing) {
                canvas.drawRect(cx-8,cy-10,cx-3,cy+10,paint);
                canvas.drawRect(cx+3,cy-10,cx+8,cy+10,paint);
            } else {
                Path play=new Path();
                play.moveTo(cx-7,cy-11); play.lineTo(cx+10,cy); play.lineTo(cx-7,cy+11); play.close();
                canvas.drawPath(play,paint);
            }
            return;
        }
        float d=button==0?-1:1; // previous points left, next points right
        Path arrow=new Path();
        arrow.moveTo(cx-7*d,cy-10); arrow.lineTo(cx+6*d,cy); arrow.lineTo(cx-7*d,cy+10); arrow.close();
        canvas.drawPath(arrow,paint);
        float bar=cx+7*d;
        canvas.drawRect(Math.min(bar,bar+3*d),cy-10,Math.max(bar,bar+3*d),cy+10,paint);
    }

    /** Draws on the GPU into the panel surface (returns null), or into a bitmap as a fallback. */
    int[] render(int activeTab, int tabFocus, int sidebarFocus,
                 int section, int level, int focus,
                 int artist, int activeAlbum, int selectedTrack, int playing,
                 int progress, int mode) {
        android.view.Surface target = surface;
        if (target != null) {
            Canvas hardware = null;
            try {
                hardware = target.lockHardwareCanvas();
                canvas = hardware;
                draw(activeTab, tabFocus, sidebarFocus, section, level, focus, artist,
                     activeAlbum, selectedTrack, playing, progress, mode);
                return null;
            } catch (RuntimeException error) {
                android.util.Log.w("VirtualCOMAND", "GPU panel draw failed", error);
            } finally {
                if (hardware != null) target.unlockCanvasAndPost(hardware);
            }
        }
        if (bitmap == null) bitmap = Bitmap.createBitmap(WIDTH, HEIGHT, Bitmap.Config.ARGB_8888);
        canvas = new Canvas(bitmap);
        draw(activeTab, tabFocus, sidebarFocus, section, level, focus, artist,
             activeAlbum, selectedTrack, playing, progress, mode);
        int[] pixels=new int[WIDTH*HEIGHT];
        bitmap.getPixels(pixels,0,WIDTH,0,0,WIDTH,HEIGHT);
        return pixels;
    }

    private void draw(int activeTab, int tabFocus, int sidebarFocus,
                      int section, int level, int focus,
                      int artist, int activeAlbum, int selectedTrack, int playing,
                      int progress, int mode) {
        long now=System.nanoTime();
        float dt=lastNanos==0?0.016f:Math.min(0.05f,(now-lastNanos)/1_000_000_000.0f);
        frameDt=dt;
        lastNanos=now;
        if (section!=oldSection || level!=oldLevel || focus!=oldFocus || activeTab!=oldTab) {
            fadingSection=oldSection;
            glowStartNanos=now;
            oldFocus=focus;
            if (activeTab!=oldTab) intro=0;
        }
        oldTab=activeTab;
        if (section!=oldSection || level!=oldLevel) {
            oldSection=section; oldLevel=level;
            displayFocus=focus-(section==2&&level==1?1:0); intro=0;
        }
        displayFocus+=((focus-(section==2&&level==1?1:0))-displayFocus)*Math.min(1,dt*13);
        intro=Math.min(1,intro+dt*4.2f);
        glow=Math.min(1f, (now-glowStartNanos)/280_000_000f);
        animating=Math.abs((focus-(section==2&&level==1?1:0))-displayFocus)>0.012f || intro<1 || glow<1;

        if (activeTab==0 && musicKit.configured())
            tabFocus=musicKit.region()==AppleMusicSdk.TABS?musicKit.tabFocus():-1;
        if (activeTab==1) tabFocus=browser.focusIndex()<2?browser.focusIndex():-1;
        canvas.drawColor(0xff080b10);
        canvas.save();
        canvas.scale(2f,2f);
        paint.setStyle(Paint.Style.FILL);
        paint.setShader(new LinearGradient(0,0,640,400,
            0xff202934,0xff080a0e,Shader.TileMode.CLAMP));
        canvas.drawRect(0,0,640,400,paint); paint.setShader(null);
        box(0,0,640,3,0,0xffe4edf3);
        for (int i=0; i<2; ++i) {
            int x=i==0?12:171, w=i==0?140:164;
            if (tabFocus==i) glass(x,8,w,35,10,true);
            else box(x,8,w,35,10,i==activeTab?0xff2b3846:0xff131a23);
            boolean disabled=i==1 && !AppleMusicSdk.BROWSER_ENABLED;
            text(i==0?"LIBRARY":"WEB",x+13,31,13,disabled?gray(95):Color.WHITE,
                i==activeTab,w-25);
            if (i==activeTab) box(x+10,40,w-20,2,1,0xffd8eaff);
        }
        text("COMAND",523,32,14,gray(172),true,105);
        if (activeTab==1) {
            if (!browser.status().isEmpty())
                text(browser.status(),32,220,18,Color.WHITE,true,565);
            renderedBrowserVersion=browser.version();
        } else if (musicKit.configured()) {
            musicKitPanel();
        } else {
            navigation(section,sidebarFocus);
            box(164,53,464,235,18,0xff111922);
            if (section==2 && level==0) artists(focus);
            else if (section!=3 && (section==2?level==2:level==1))
                tracks(activeAlbum,focus);
            else albums(section==3?1:section,artist,section==3?0:focus);
            nowPlaying(activeAlbum,selectedTrack,progress,playing!=0,
                section==3||sidebarFocus==3);
            if (glow<1 && fadingSection>=0 && fadingSection!=section) {
                RectF previous=fadingSection==3 ?
                    new RectF(12,302,628,388) :
                    new RectF(21,93+fadingSection*60,143,142+fadingSection*60);
                paint.setStyle(Paint.Style.STROKE);
                paint.setStrokeWidth(2);
                paint.setColor(Color.argb((int)((1-glow)*150),180,220,255));
                canvas.drawRoundRect(previous,12,12,paint);
                paint.setStyle(Paint.Style.FILL);
            }
        }
        if (intro<1) box(12,53,616,338,12,
            Color.argb((int)((1-intro)*85),3,7,12));
        canvas.restore();
    }
}
