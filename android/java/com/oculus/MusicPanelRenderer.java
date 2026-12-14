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
    static final int WIDTH = 640, HEIGHT = 400;
    private final Bitmap bitmap = Bitmap.createBitmap(WIDTH, HEIGHT, Bitmap.Config.ARGB_8888);
    private final Canvas canvas = new Canvas(bitmap);
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Typeface regular, bold;
    private float displayFocus = 0, intro = 0;
    private int oldSection = -1, oldLevel = -1;
    private long lastNanos = 0;
    private boolean animating = true;

    MusicPanelRenderer(Context context) {
        Typeface font;
        try { font = Typeface.createFromAsset(context.getAssets(), "fonts/WorkSans-Regular.ttf"); }
        catch (RuntimeException missing) { font = Typeface.create("sans-serif", Typeface.NORMAL); }
        regular = font;
        bold = Typeface.create(font, Typeface.BOLD);
    }

    boolean isAnimating() { return animating; }
    private static int gray(int value) { return Color.rgb(value, value, value); }

    private void box(float x, float y, float w, float h, float r, int color) {
        paint.setShader(null); paint.setStyle(Paint.Style.FILL); paint.setColor(color);
        canvas.drawRoundRect(new RectF(x, y, x+w, y+h), r, r, paint);
    }

    private void glass(float x, float y, float w, float h, float r, boolean active) {
        RectF area = new RectF(x, y, x+w, y+h);
        paint.setStyle(Paint.Style.FILL);
        paint.setShader(new LinearGradient(x, y, x, y+h,
            active ? 0xff6b7986 : 0xff343e49,
            active ? 0xff202831 : 0xff11171e, Shader.TileMode.CLAMP));
        canvas.drawRoundRect(area, r, r, paint);
        paint.setShader(null); paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(active ? 2.2f : 1.0f);
        paint.setColor(active ? 0xfff3faff : 0xff67737d);
        canvas.drawRoundRect(area, r, r, paint);
        paint.setStyle(Paint.Style.FILL);
        box(x+4, y+4, w-8, Math.max(3, h*0.32f), r-3,
            active ? 0x55ffffff : 0x20ffffff);
        box(x+8, y+h-5, w-16, 1, 0, active ? 0x77ffffff : 0x22ffffff);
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
        if (active) box(x-5,y-5,size+10,size+10,13,0x44ffffff);
        box(x+6, y+8, size, size, 9, 0xaa000000);
        Path clip = new Path();
        clip.addRoundRect(new RectF(x, y, x+size, y+size), 9, 9, Path.Direction.CW);
        canvas.save(); canvas.clipPath(clip);
        paint.setStyle(Paint.Style.FILL);
        paint.setShader(new LinearGradient(x, y, x+size, y+size,
            album.topColor, album.bottomColor, Shader.TileMode.CLAMP));
        canvas.drawRect(x, y, x+size, y+size, paint); paint.setShader(null);
        paint.setStyle(Paint.Style.STROKE);
        paint.setColor(0xaaffffff); paint.setStrokeWidth(Math.max(2, size*0.017f));
        for (int i=0; i<4; ++i)
            canvas.drawCircle(x+size*(0.40f+id*0.04f), y+size*0.41f,
                size*(0.16f+i*0.13f), paint);
        paint.setStyle(Paint.Style.FILL);
        box(x, y+size*0.70f, size, size*0.30f, 0, 0x99000000);
        text(album.artist.toUpperCase(), x+8, y+size*0.82f,
            Math.max(9,size*0.069f), Color.WHITE, true, size-16);
        text(album.title.toUpperCase(), x+8, y+size*0.93f,
            Math.max(10,size*0.082f), Color.WHITE, true, size-16);
        canvas.restore();
        paint.setStyle(Paint.Style.STROKE); paint.setStrokeWidth(active ? 3 : 1);
        paint.setColor(active ? Color.WHITE : 0xffabb6c0);
        canvas.drawRoundRect(new RectF(x,y,x+size,y+size),9,9,paint);
        paint.setStyle(Paint.Style.FILL);
    }

    private void navigation(int section) {
        glass(12,54,140,285,18,false);
        text("LIBRARY",26,81,11,gray(205),true,115);
        for (int i=0; i<4; ++i) {
            int y=93+i*56;
            glass(22,y,120,48,12,i==section);
            text(i==0?"◈":i==1?"M":i==2?"K":"♫",33,y+30,19,gray(240),true,25);
            text(MusicLibrary.SECTIONS[i],61,y+28,12,
                i==section?Color.WHITE:gray(195),i==section,73);
        }
        text("2+ FINGERS",26,356,10,gray(165),true,115);
        text("SWIPE SECTIONS",26,371,10,gray(165),false,115);
    }

    private void albums(int section, int focus) {
        text(section==0?"Featured albums":MusicLibrary.SECTIONS[section],
            175,86,23,Color.WHITE,true,430);
        text("ALBUMS  /  COVER FLOW",176,107,11,gray(178),true,300);
        canvas.save(); canvas.clipRect(166,113,631,310);
        int count=section==0?5:section==1?3:2;
        for (int distance=count; distance>=0; --distance) {
            for (int i=0; i<count; ++i) {
                float offset=i-displayFocus, depth=Math.min(2.4f,Math.abs(offset));
                if (Math.round(Math.abs(offset))!=distance || depth>2.3f) continue;
                cover(MusicLibrary.albumIndex(section,i),398+offset*141,
                    124+depth*25,165-depth*35,i==focus);
            }
        }
        canvas.restore();
        int albumId=MusicLibrary.albumIndex(section,focus);
        if (albumId>=0) {
            MusicLibrary.Album album=MusicLibrary.ALBUMS[albumId];
            text(album.title,176,328,18,Color.WHITE,true,302);
            text(album.artist+"  ·  "+album.year+"  ·  "+album.tracks.length+" tracks",
                176,346,12,gray(183),false,320);
        }
        glass(496,311,125,38,12,true);
        text("OPEN ALBUM",508,335,11,Color.WHITE,true,104);
    }

    private void tracks(int albumId, int focus) {
        MusicLibrary.Album album=MusicLibrary.ALBUMS[Math.max(0,Math.min(4,albumId))];
        text("‹  "+album.title,177,86,22,Color.WHITE,true,340);
        text(album.artist+"  ·  "+album.year+"  ·  TRACKS",178,108,
            11,gray(178),false,320);
        cover(Math.max(0,Math.min(4,albumId)),578,57,70,false);
        int start=Math.max(0,focus-3);
        start=Math.min(start,Math.max(0,album.tracks.length+1-5));
        for (int row=0; row<5; ++row) {
            int index=start+row;
            if (index>album.tracks.length) break;
            int y=132+row*43;
            glass(176,y,444,37,10,index==focus);
            text(index==0?"‹":String.format(java.util.Locale.US,"%02d",index),
                191,y+24,13,gray(230),true,30);
            text(index==0?"Back to albums":album.tracks[index-1],
                232,y+24,13,Color.WHITE,index==focus,365);
        }
        text("SELECT TRACK FOR NOW PLAYING MOCK · NO AUDIO",176,365,
            11,gray(174),false,440);
    }

    private void nowPlaying(int albumId, int trackId, int focus, boolean playing) {
        text("Now Playing",175,87,24,Color.WHITE,true,360);
        text("OFFLINE PROTOTYPE  /  NO AUDIO",177,110,11,gray(178),true,350);
        if (albumId<0 || trackId<0) {
            glass(177,136,443,180,18,false);
            text("Choose a track from an album",200,223,20,Color.WHITE,true,395);
            return;
        }
        MusicLibrary.Album album=MusicLibrary.ALBUMS[albumId];
        cover(albumId,258,138,160,true);
        glass(362,142,255,160,18,false);
        text(album.tracks[Math.min(trackId,album.tracks.length-1)],
            380,193,18,Color.WHITE,true,215);
        text(album.artist,380,218,13,gray(199),false,215);
        text(album.title,380,238,11,gray(173),false,215);
        text(playing ? "SIMULATED PLAYBACK" : "PAUSED  ·  NO AUDIO",
            380,267,11,gray(183),true,215);
        box(380,281,214,3,1,0xff81909d);
        if (playing) box(380,281,67,3,1,Color.WHITE);
        for (int i=0; i<3; ++i) {
            int x=379+i*80;
            glass(x,313,69,37,11,i==focus);
            text(i==0?"|◀":i==1?(playing?"Ⅱ":"▶"):"▶|",
                x+24,338,15,Color.WHITE,true,30);
        }
    }

    int[] render(int section, int level, int focus, int activeAlbum,
                 int selectedTrack, int playing, int mode) {
        long now=System.nanoTime();
        float dt=lastNanos==0?0.016f:Math.min(0.05f,(now-lastNanos)/1_000_000_000.0f);
        lastNanos=now;
        if (section!=oldSection || level!=oldLevel) {
            oldSection=section; oldLevel=level; displayFocus=focus; intro=0;
        }
        displayFocus+=(focus-displayFocus)*Math.min(1,dt*13);
        intro=Math.min(1,intro+dt*4.2f);
        animating=Math.abs(focus-displayFocus)>0.012f || intro<1;

        canvas.drawColor(0xff080b10);
        paint.setStyle(Paint.Style.FILL);
        paint.setShader(new LinearGradient(0,0,WIDTH,HEIGHT,
            0xff202934,0xff080a0e,Shader.TileMode.CLAMP));
        canvas.drawRect(0,0,WIDTH,HEIGHT,paint); paint.setShader(null);
        box(0,0,WIDTH,3,0,0xffe4edf3);
        text("COMAND",17,35,19,Color.WHITE,true,120);
        text("MUSIC",121,35,12,gray(180),true,90);
        glass(435,11,190,30,13,false);
        text("MOCK LIBRARY  ·  NO AUDIO",447,31,10,gray(220),true,170);
        navigation(section);
        glass(164,53,464,306,20,false);
        if (section==3) nowPlaying(activeAlbum,selectedTrack,focus,playing!=0);
        else if (level==1) tracks(activeAlbum,focus);
        else albums(section,focus);
        if (intro<1)
            box(164,53,464,306,20,Color.argb((int)((1-intro)*145),3,7,12));
        text("WHEEL: TURN  ·  PAD: SLIDE  ·  TAP: OPEN",177,386,
            10,gray(180),true,440);
        int[] pixels=new int[WIDTH*HEIGHT];
        bitmap.getPixels(pixels,0,WIDTH,0,0,WIDTH,HEIGHT);
        return pixels;
    }
}
