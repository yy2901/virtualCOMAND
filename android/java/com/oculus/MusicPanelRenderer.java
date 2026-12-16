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
    // Built-in offline demo library (MusicLibrary), kept but not shown without MusicKit.
    private static final boolean SHOW_DEMO_LIBRARY = false;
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

    private boolean flatCap; // Square lower edge for the next crystal()'s specular cap.

    private static int argb(int alpha, int rgb) { return (alpha<<24)|(rgb&0xffffff); }

    /**
     * Crystal button: a dark body with a gradient specular cap that follows the rounded
     * outline at the top, a soft glow rising from the bottom for volume, and a light rim.
     * {@code focused} brightens the body and adds the focus halo.
     */
    private void crystal(float x, float y, float w, float h, float r, int tint, boolean focused) {
        crystal(x,y,w,h,r,tint,focused,false);
    }

    // Soft light pooled at the bottom of a rounded area, fading upwards and sideways.
    private void bottomGlow(float x, float y, float w, float h, float r, float reach, int color) {
        Path outline=new Path();
        outline.addRoundRect(new RectF(x,y,x+w,y+h),r,r,Path.Direction.CW);
        canvas.save(); canvas.clipPath(outline);
        android.graphics.RadialGradient light=new android.graphics.RadialGradient(0,0,1,
            new int[]{color,argb(Color.alpha(color)*2/5,color),0},new float[]{0,0.5f,1},
            Shader.TileMode.CLAMP);
        android.graphics.Matrix m=new android.graphics.Matrix();
        m.setScale(w*0.62f,reach); m.postTranslate(x+w/2,y+h);
        light.setLocalMatrix(m);
        paint.setStyle(Paint.Style.FILL); paint.setShader(light);
        canvas.drawRect(x,y+h-reach,x+w,y+h,paint);
        paint.setShader(null);
        canvas.restore();
    }

    // Recessed fill: shadow falling from the top edge, light caught by the lower edge.
    private void pressedFill(float x, float y, float w, float h) {
        paint.setStyle(Paint.Style.FILL);
        paint.setShader(new LinearGradient(0,y,0,y+h,
            new int[]{0xd0000000,0x70000000,0x50000000},new float[]{0,0.35f,1},
            Shader.TileMode.CLAMP));
        canvas.drawRect(x,y,x+w,y+h,paint);
        paint.setShader(new LinearGradient(0,y+h*0.55f,0,y+h,0x00ffffff,0x14ffffff,
            Shader.TileMode.CLAMP));
        canvas.drawRect(x,y+h*0.55f,x+w,y+h,paint);
        paint.setShader(null);
    }

    private void crystal(float x, float y, float w, float h, float r, int tint, boolean focused,
                         boolean pressed) {
        if (pressed) { pressedCrystal(x,y,w,h,r,focused); return; }
        RectF area=new RectF(x,y,x+w,y+h);
        Path outline=new Path(); outline.addRoundRect(area,r,r,Path.Direction.CW);
        paint.setStyle(Paint.Style.FILL);
        if (focused) {
            paint.setShader(null); paint.setColor(0xff000000);
            paint.setShadowLayer(8+glow*8,0,0,0xb0a9dfff);
            canvas.drawPath(outline,paint);
            paint.clearShadowLayer();
        }
        int top=focused?0xff3a4757:0xff222a34, bottom=focused?0xff121821:0xff0b0f14;
        if (tint!=0) { top=blend(top,tint,0.35f); bottom=blend(bottom,tint,0.2f); }
        paint.setShader(new LinearGradient(x,y,x,y+h,top,bottom,Shader.TileMode.CLAMP));
        canvas.drawPath(outline,paint);
        canvas.save(); canvas.clipPath(outline);
        // Bottom glow: an ellipse of light under the lower edge, fading upwards.
        float glowH=h*0.55f;
        android.graphics.RadialGradient bottomGlow=new android.graphics.RadialGradient(
            0,0,1,new int[]{focused?0x55bfe6ff:0x38c8dcf0,focused?0x1cbfe6ff:0x12c8dcf0,0},
            new float[]{0,0.55f,1},Shader.TileMode.CLAMP);
        android.graphics.Matrix glowMatrix=new android.graphics.Matrix();
        glowMatrix.setScale(w*0.62f,glowH); glowMatrix.postTranslate(x+w/2,y+h);
        bottomGlow.setLocalMatrix(glowMatrix);
        paint.setShader(bottomGlow);
        canvas.drawRect(x,y+h-glowH,x+w,y+h,paint);
        // Specular cap hugging the rim: top corners follow the button's radius; the bottom
        // corners are 50%-wide ellipses (like CSS border-radius %), so the lower edge is one
        // continuous arc. Left/right sides keep top + bottom radii within the cap height.
        float inset=1.0f, rr=Math.max(0,r-inset), capW=w-2*inset;
        float capH=Math.min(h-2*inset,Math.max(h*0.48f,rr+h*0.22f));
        float lowerY=flatCap?0:Math.max(1,capH-rr), lowerX=flatCap?0:capW/2;
        Path cap=new Path();
        cap.addRoundRect(new RectF(x+inset,y+inset,x+w-inset,y+inset+capH),
            new float[]{rr,rr,rr,rr,lowerX,lowerY,lowerX,lowerY},Path.Direction.CW);
        paint.setShader(new LinearGradient(0,y+inset,0,y+inset+capH,
            new int[]{focused?0x9cffffff:0x70ffffff,focused?0x2effffff:0x1effffff,0x00ffffff},
            new float[]{0,0.45f,1},Shader.TileMode.CLAMP));
        canvas.drawPath(cap,paint);
        canvas.restore();
        // Rim: bright at the top, fading towards the bottom.
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(focused?1.6f:0.9f);
        paint.setShader(new LinearGradient(0,y,0,y+h,
            focused?0xf0f2faff:0x80ffffff,focused?0x80a9dfff:0x20ffffff,Shader.TileMode.CLAMP));
        RectF rim=new RectF(x+0.5f,y+0.5f,x+w-0.5f,y+h-0.5f);
        canvas.drawRoundRect(rim,r-0.5f,r-0.5f,paint);
        paint.setShader(null); paint.setStyle(Paint.Style.FILL);
    }

    // The current tab or section looks pushed into the panel: no specular cap, a top
    // inner shadow, and a rim that is dark above and lit below.
    private void pressedCrystal(float x, float y, float w, float h, float r, boolean focused) {
        Path outline=new Path();
        outline.addRoundRect(new RectF(x,y,x+w,y+h),r,r,Path.Direction.CW);
        paint.setStyle(Paint.Style.FILL);
        if (focused) {
            paint.setShader(null); paint.setColor(0xff000000);
            paint.setShadowLayer(8+glow*8,0,0,0xb0a9dfff);
            canvas.drawPath(outline,paint);
            paint.clearShadowLayer();
        }
        paint.setShader(new LinearGradient(0,y,0,y+h,
            focused?0xff0b1017:0xff040507,focused?0xff222c38:0xff141a21,Shader.TileMode.CLAMP));
        canvas.drawPath(outline,paint);
        canvas.save(); canvas.clipPath(outline);
        pressedFill(x,y,w,h);
        canvas.restore();
        bottomGlow(x,y,w,h,r,h*0.5f,focused?0x30bfe6ff:0x1cc8dcf0);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(focused?1.6f:0.9f);
        paint.setShader(new LinearGradient(0,y,0,y+h,
            focused?0xf0f2faff:0xa0000000,focused?0x80a9dfff:0x50ffffff,Shader.TileMode.CLAMP));
        canvas.drawRoundRect(new RectF(x+0.5f,y+0.5f,x+w-0.5f,y+h-0.5f),r-0.5f,r-0.5f,paint);
        paint.setShader(null); paint.setStyle(Paint.Style.FILL);
    }

    private static int blend(int a, int b, float t) {
        return Color.argb(255,
            (int)(Color.red(a)+(Color.red(b)-Color.red(a))*t),
            (int)(Color.green(a)+(Color.green(b)-Color.green(a))*t),
            (int)(Color.blue(a)+(Color.blue(b)-Color.blue(a))*t));
    }

    // Focus treatment shared by every button: an outward glow (as behind Back and the
    // transport buttons) and a rim that runs from bright white at the top to blue below.
    private void focusHalo(Path shape, float y, float h) {
        canvas.save();
        canvas.clipOutPath(shape);
        paint.setShader(null); paint.setStyle(Paint.Style.FILL); paint.setColor(0xff000000);
        paint.setShadowLayer(8+glow*8,0,0,0xb0a9dfff);
        canvas.drawPath(shape,paint);
        paint.clearShadowLayer();
        canvas.restore();
        focusRim(shape,y,h);
    }

    private void focusRim(Path shape, float y, float h) {
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(1.6f);
        paint.setShader(new LinearGradient(0,y,0,y+h,0xf0f2faff,0x80a9dfff,Shader.TileMode.CLAMP));
        canvas.drawPath(shape,paint);
        paint.setShader(null); paint.setStyle(Paint.Style.FILL);
    }

    private void outlineFocus(float x, float y, float w, float h, float r) {
        paint.setShader(null); paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(1.6f); paint.setColor(0xffeaf7ff);
        paint.setShadowLayer(8+glow*8,0,0,0xb0a9dfff);
        canvas.drawRoundRect(new RectF(x,y,x+w,y+h),r,r,paint);
        paint.clearShadowLayer(); paint.setStyle(Paint.Style.FILL);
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

    private static final float FLOW_TOP = 102, FLOW_SIZE = 148;
    private float flowCenter = 396; // Legacy demo flow sits right of its sidebar.

    /**
     * Cover-flow transform for a cover at {@code offset} from the focus: side covers turn
     * up to 62 degrees towards the centre and recede in depth. Leaves the canvas saved;
     * draw the cover centred at x = 0, then call sideShade() and canvas.restore().
     */
    private void perspective(float offset) {
        float clamped=Math.max(-1,Math.min(1,offset)), distance=Math.abs(offset);
        float x=flowCenter+(distance<=1 ? offset*96 :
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
        flowCenter=396;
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

    // Pills above, full-width cover flow, then sections beside Now Playing along the bottom.
    // PAD: panel edge to content, GAP: between blocks, INSET: inside a block.
    private static final float PAD = 16, GAP = 10, INSET = 12;
    private static final float MAIN_L = PAD, MAIN_R = 640 - PAD, MAIN_C = 320;
    private static final float BOTTOM_H = 88, BOTTOM_Y = 400 - PAD - BOTTOM_H;
    private static final float SECTION_W = 128, SECTION_H = 26;
    private static final float NOW_X = MAIN_L + SECTION_W + GAP, NOW_W = MAIN_R - NOW_X;

    private void centered(String value, float y, float size, int color, boolean heavy,
                          float maxWidth) {
        paint.setTextAlign(Paint.Align.CENTER);
        text(value, MAIN_C, y, size, color, heavy, maxWidth);
        paint.setTextAlign(Paint.Align.LEFT);
    }

    private void musicKitPanel() {
        int region=musicKit.region();
        int sideFocus=region==AppleMusicSdk.SIDEBAR?musicKit.sidebarFocus():-1;
        boolean contentFocus=region==AppleMusicSdk.CENTER;
        // One crystal container for the sections; rows inside are flat.
        flatCap=true;
        crystal(MAIN_L,BOTTOM_Y,SECTION_W,BOTTOM_H,16,0,false);
        flatCap=false;
        int rows=AppleMusicSdk.SECTIONS.length;
        float rowH=BOTTOM_H/rows;
        Path container=new Path();
        // Inside the frame's rim, so row fills never cover its lit border.
        float rim=1.6f;
        container.addRoundRect(new RectF(MAIN_L+rim,BOTTOM_Y+rim,
            MAIN_L+SECTION_W-rim,BOTTOM_Y+BOTTOM_H-rim),16-rim,16-rim,Path.Direction.CW);
        canvas.save(); canvas.clipPath(container);
        {
            // The current row replaces the frame's cap and glow with its own opaque recess,
            // so the frame's lighting does not stack on top of the pressed look.
            float py=BOTTOM_Y+musicKit.section()*rowH;
            paint.setStyle(Paint.Style.FILL);
            paint.setShader(new LinearGradient(0,py,0,py+rowH,0xff030406,0xff12171e,
                Shader.TileMode.CLAMP));
            canvas.drawRect(MAIN_L,py,MAIN_L+SECTION_W,py+rowH,paint);
            paint.setShader(null);
            pressedFill(MAIN_L,py,SECTION_W,rowH);
            box(MAIN_L,py,SECTION_W,1.2f,0,0xc0000000);
        }
        // Edge-to-edge focus fill for the whole row, clipped to the container corners.
        if (sideFocus>=0) {
            float fy=BOTTOM_Y+sideFocus*rowH;
            paint.setStyle(Paint.Style.FILL);
            paint.setShader(new LinearGradient(0,fy,0,fy+rowH,
                new int[]{0x46ffffff,0x1cbfe6ff,0x30bfe6ff},new float[]{0,0.6f,1},
                Shader.TileMode.CLAMP));
            canvas.drawRect(MAIN_L,fy,MAIN_L+SECTION_W,fy+rowH,paint);
            paint.setShader(null);
        }
        // Edge-to-edge engraved dividers: a dark groove over a faint light edge.
        for (int i=1; i<rows; ++i) {
            float dy=BOTTOM_Y+i*rowH;
            box(MAIN_L,dy-1,SECTION_W,1,0,0xc0000000);
            box(MAIN_L,dy,SECTION_W,1,0,0x22ffffff);
        }
        canvas.restore();
        if (sideFocus>=0) {
            // Focus halo around the focused row only, following its shape: the first and
            // last rows take the frame's outer corners, the middle row is square.
            float fy=BOTTOM_Y+sideFocus*rowH, top=sideFocus==0?16:0, bottom=sideFocus==rows-1?16:0;
            Path row=new Path();
            row.addRoundRect(new RectF(MAIN_L+0.8f,fy+0.8f,MAIN_L+SECTION_W-0.8f,fy+rowH-0.8f),
                new float[]{top,top,top,top,bottom,bottom,bottom,bottom},Path.Direction.CW);
            focusHalo(row,fy,rowH);
        }
        for (int i=0; i<rows; ++i) {
            float y=BOTTOM_Y+i*rowH;
            boolean selected=musicKit.section()==i;
            text(AppleMusicSdk.SECTIONS[i],MAIN_L+INSET+4,y+rowH/2+4.5f,12,
                selected||sideFocus==i?Color.WHITE:gray(170),selected||sideFocus==i,SECTION_W-30);
        }
        if (!musicKit.connected()) {
            centered(musicKit.status(),127,17,Color.WHITE,true,560);
            crystal(MAIN_C-183,158,366,65,20,0,true);
            centered("CONNECT APPLE MUSIC",198,20,Color.WHITE,true,330);
        } else {
            java.util.List<AppleMusicSdk.Item> entries=musicKit.items();
            int focus=musicKit.focus(), level=musicKit.level();
            {
                boolean backFocused=contentFocus && musicKit.backFocus();
                float headingX=MAIN_L, top=MAIN_TOP+PAD;
                if (level>0) {
                    crystal(headingX,top,80,28,14,0,backFocused);
                    text("‹ Back",headingX+INSET,top+19,12,Color.WHITE,backFocused,60);
                    headingX+=80+GAP;
                }
                text(musicKit.heading(),headingX,top+21,20,Color.WHITE,true,MAIN_R-headingX);
                if (Math.abs(focus-kitDisplayFocus)>3) kitDisplayFocus=focus;
                kitDisplayFocus+=(focus-kitDisplayFocus)*Math.min(1,frameDt*13);
                if (Math.abs(focus-kitDisplayFocus)>0.012f) animating=true;
                else kitDisplayFocus=focus;
                flowCenter=MAIN_C;
                canvas.save(); canvas.clipRect(MAIN_L,FLOW_TOP-20,MAIN_R,FLOW_TOP+FLOW_SIZE+20);
                for (int distance=4; distance>=0; --distance) {
                    for (int i=Math.max(0,focus-5); i<Math.min(entries.size(),focus+6); ++i) {
                        float offset=i-kitDisplayFocus, depth=Math.min(3.4f,Math.abs(offset));
                        if (Math.round(Math.abs(offset))!=distance || depth>3.3f) continue;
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
                    centered(item.title,FLOW_TOP+FLOW_SIZE+18,16,Color.WHITE,true,MAIN_R-MAIN_L);
                    if (!item.subtitle.isEmpty())
                        centered(item.subtitle,FLOW_TOP+FLOW_SIZE+33,11,gray(183),false,MAIN_R-MAIN_L);
                } else if (!musicKit.status().isEmpty())
                    centered(musicKit.status(),180,15,0xffbdcdd8,false,560);
            }
        }
        // Locked Now Playing highlights the panel only; a tap unlocks the transport.
        boolean nowLocked=region==AppleMusicSdk.NOW && !musicKit.nowEngaged();
        box(NOW_X,BOTTOM_Y,NOW_W,BOTTOM_H,16,0xff0d1116);
        bottomGlow(NOW_X,BOTTOM_Y,NOW_W,BOTTOM_H,16,BOTTOM_H*0.9f,0x2ec8dcf0);
        if (region==AppleMusicSdk.NOW) outlineFocus(NOW_X,BOTTOM_Y,NOW_W,BOTTOM_H,16);
        float coverX=NOW_X+INSET, coverY=BOTTOM_Y+INSET, textX=coverX+64+INSET;
        android.graphics.Bitmap nowCover=musicKit.nowCover();
        RectF coverRect=new RectF(coverX,coverY,coverX+64,coverY+64);
        if (nowCover!=null) {
            Path clip=new Path();
            clip.addRoundRect(coverRect,8,8,Path.Direction.CW);
            canvas.save(); canvas.clipPath(clip);
            paint.setShader(null); paint.setColor(Color.WHITE);
            canvas.drawBitmap(nowCover,null,coverRect,paint);
            canvas.restore();
        } else box(coverX,coverY,64,64,8,0xff324252);
        float buttonW=50, buttonH=52, buttonStep=buttonW+6;
        float buttonsX=MAIN_R-INSET-buttonW-2*buttonStep, barW=buttonsX-GAP-textX;
        float buttonY=BOTTOM_Y+(BOTTOM_H-buttonH)/2;
        text(nowLocked?"NOW PLAYING  \u00b7  TAP TO CONTROL":"NOW PLAYING",
            textX,coverY+11,11,0xff9db0c0,true,barW);
        text(musicKit.nowTitle(),textX,coverY+39,18,Color.WHITE,true,barW);
        box(textX,coverY+56,barW,3,1,0xff53606c);
        box(textX,coverY+56,barW*musicKit.progress()/1000f,3,1,
            region==AppleMusicSdk.NOW && !nowLocked ? 0xff5ee4d2 : 0xffeaf7ff);
        for (int i=0;i<3;++i) {
            float x=buttonsX+i*buttonStep;
            crystal(x,buttonY,buttonW,buttonH,16,0,
                region==AppleMusicSdk.NOW && !nowLocked && musicKit.nowButton()==i);
            transportIcon(i,x+buttonW/2,buttonY+buttonH/2,musicKit.playing());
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

    // Logical (640 x 400) layout. The web page fills rows MAIN_TOP..400 (kWebOffsetY in
    // XrPassthroughGl.h); AppleMusicBrowser mirrors the pill rects for spatial navigation.
    static final float MAIN_TOP = 48, TAB_H = 34, TAB_Y = MAIN_TOP - 10 - TAB_H;
    static final float TAB_W = 112, TAB_GAP = 10, CORNER = 18;
    private static final int PANEL_FILL = 0xff000000;
    static final float[] TAB_X = {320-TAB_GAP/2-TAB_W, 320+TAB_GAP/2};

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
        // The strip above the main panel stays transparent so the tab pills float.
        canvas.drawColor(Color.TRANSPARENT, android.graphics.PorterDuff.Mode.CLEAR);
        canvas.save();
        canvas.scale(2f,2f);
        paint.setStyle(Paint.Style.FILL);
        box(0,MAIN_TOP,640,400-MAIN_TOP,CORNER,PANEL_FILL);
        {
            // Broad, soft reflection falling from the top edge of the panel.
            Path panel=new Path();
            panel.addRoundRect(new RectF(0,MAIN_TOP,640,400),CORNER,CORNER,Path.Direction.CW);
            canvas.save(); canvas.clipPath(panel);
            android.graphics.RadialGradient reflection=new android.graphics.RadialGradient(
                0,0,1,new int[]{0x2ec8dcf0,0x12c8dcf0,0},new float[]{0,0.5f,1},
                Shader.TileMode.CLAMP);
            android.graphics.Matrix m=new android.graphics.Matrix();
            m.setScale(400,190); m.postTranslate(320,MAIN_TOP);
            reflection.setLocalMatrix(m);
            paint.setStyle(Paint.Style.FILL); paint.setShader(reflection);
            canvas.drawRect(0,MAIN_TOP,640,MAIN_TOP+190,paint);
            paint.setShader(null);
            canvas.restore();
        }
        for (int i=0; i<2; ++i) {
            float x=TAB_X[i];
            crystal(x,TAB_Y,TAB_W,TAB_H,TAB_H/2,0,tabFocus==i,i==activeTab);
            boolean disabled=i==1 && !AppleMusicSdk.BROWSER_ENABLED;
            paint.setTextAlign(Paint.Align.CENTER);
            text(i==0?"MUSIC":"WEB",x+TAB_W/2,TAB_Y+22,13,
                disabled?gray(95):i==activeTab||tabFocus==i?Color.WHITE:gray(176),
                i==activeTab,TAB_W-24);
            paint.setTextAlign(Paint.Align.LEFT);
        }
        if (activeTab==1) {
            if (!browser.status().isEmpty())
                text(browser.status(),32,220,18,Color.WHITE,true,565);
            renderedBrowserVersion=browser.version();
        } else if (musicKit.configured()) {
            musicKitPanel();
        } else if (!SHOW_DEMO_LIBRARY) {
            centered("Apple Music is not configured",220,17,Color.WHITE,true,560);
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
        if (intro<1) box(0,MAIN_TOP,640,400-MAIN_TOP,CORNER,
            Color.argb((int)((1-intro)*85),3,7,12));
        canvas.restore();
    }
}
