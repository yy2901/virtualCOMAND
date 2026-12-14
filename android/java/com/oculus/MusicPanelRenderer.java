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
    private final Bitmap bitmap = Bitmap.createBitmap(WIDTH, HEIGHT, Bitmap.Config.ARGB_8888);
    private final Canvas canvas = new Canvas(bitmap);
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final AppleMusicBrowser browser;
    private final AppleMusicSdk musicKit;
    private int renderedBrowserVersion = -1;
    private int renderedSdkVersion = -1;
    private final Typeface regular, bold;
    private final Bitmap[] covers = new Bitmap[MusicLibrary.ALBUMS.length];
    private float displayFocus = 0, intro = 0;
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
                cover(MusicLibrary.albumIndex(section,i,artist),398+offset*137,
                    98+depth*24,157-depth*33,i==coverFocus);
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
        for (int i=0; i<4; ++i) {
            int y=66+i*53;
            if (musicKit.section()==i) glass(20,y,124,43,10,true);
            else box(20,y,124,43,10,0xff192430);
            text(AppleMusicSdk.SECTIONS[i],28,y+28,13,Color.WHITE,
                musicKit.section()==i,110);
        }
        box(164,53,464,235,17,0xff111922);
        if (!musicKit.connected()) {
            text(musicKit.status(),190,127,17,Color.WHITE,true,410);
            glass(206,158,366,65,14,true);
            text("CONNECT APPLE MUSIC",230,198,20,Color.WHITE,true,330);
        } else {
            java.util.List<AppleMusicSdk.Item> entries=musicKit.items();
            int focus=musicKit.focus(), level=musicKit.level();
            if (musicKit.section()==3) {
                text("NOW PLAYING",185,90,14,0xffb7c9d8,true,280);
                text(musicKit.nowTitle(),185,160,25,Color.WHITE,true,415);
            } else if (level==0 && musicKit.section()!=2 && !entries.isEmpty()) {
                int start=Math.max(0,Math.min(entries.size()-1,focus)-1);
                for (int i=0;i<3 && start+i<entries.size();++i) {
                    AppleMusicSdk.Item item=entries.get(start+i);
                    int x=180+i*146;
                    if (start+i==focus) glass(x-3,63,139,206,10,true);
                    else box(x-3,63,139,206,10,0xff1b2734);
                    if (item.cover!=null) {
                        paint.setShader(null); paint.setColor(Color.WHITE);
                        canvas.drawBitmap(item.cover,null,new RectF(x,72,x+128,200),paint);
                    } else box(x,72,128,128,8,0xff324252);
                    text(item.title,x+5,227,15,Color.WHITE,true,120);
                    text(item.subtitle,x+5,249,11,0xffa3b4c3,false,120);
                }
            } else {
                int start=Math.max(0,focus-2);
                int count=entries.size()+(level>0?1:0);
                for (int i=start;i<Math.min(count,start+5);++i) {
                    int y=65+(i-start)*43;
                    if (i==focus) glass(178,y,435,40,9,true);
                    else box(178,y,435,40,9,0xff1a2633);
                    AppleMusicSdk.Item item=i==0 && level>0?null:
                        entries.get(i-(level>0?1:0));
                    text(item==null?"‹ Back":item.title,191,y+26,15,Color.WHITE,i==focus,392);
                }
            }
            if (!musicKit.status().isEmpty())
                text(musicKit.status(),184,279,11,0xffbdcdd8,false,426);
        }
        box(12,302,616,86,16,0xff151f2b);
        text("NOW PLAYING",31,328,11,0xff9db0c0,true,140);
        text(musicKit.nowTitle(),31,361,19,Color.WHITE,true,474);
        box(180,375,330,3,1,0xff53606c);
        box(180,375,330*musicKit.progress()/1000f,3,1,0xffeaf7ff);
        if (musicKit.section()==3) glass(540,317,69,55,12,true);
        text(musicKit.playing()?"Ⅱ":"▶",558,353,23,Color.WHITE,true,35);
        renderedSdkVersion=musicKit.version();
    }

    int[] render(int activeTab, int tabFocus, int sidebarFocus,
                 int section, int level, int focus,
                 int artist, int activeAlbum, int selectedTrack, int playing,
                 int progress, int mode) {
        long now=System.nanoTime();
        float dt=lastNanos==0?0.016f:Math.min(0.05f,(now-lastNanos)/1_000_000_000.0f);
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
            text(i==0?"LIBRARY":"APPLE MUSIC",x+13,31,13,Color.WHITE,
                i==activeTab,w-25);
            if (i==activeTab) box(x+10,40,w-20,2,1,0xffd8eaff);
        }
        text("COMAND",523,32,14,gray(172),true,105);
        if (activeTab==1) {
            box(12,53,616,338,12,0xff10161e);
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
        int[] pixels=new int[WIDTH*HEIGHT];
        bitmap.getPixels(pixels,0,WIDTH,0,0,WIDTH,HEIGHT);
        return pixels;
    }
}
