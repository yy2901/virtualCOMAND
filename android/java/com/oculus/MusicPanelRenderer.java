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
    private final Bitmap[] covers = new Bitmap[MusicLibrary.ALBUMS.length];
    private float displayFocus = 0, intro = 0;
    private float glow = 0;
    private int oldSection = -1, oldLevel = -1, oldFocus = -1;
    private int fadingSection = -1;
    private long glowStartNanos = 0;
    private long lastNanos = 0;
    private boolean animating = true;

    MusicPanelRenderer(Context context) {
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

    private void navigation(int section) {
        box(12,53,140,235,16,0xff10161e);
        text("LIBRARY",26,80,11,gray(185),true,110);
        for (int i=0; i<3; ++i) {
            int y=93+i*60;
            if (i==section) glass(21,y,122,49,11,true);
            else box(21,y,122,49,11,0xff17202a);
            text(MusicLibrary.SECTIONS[i],32,y+30,14,
                i==section?Color.WHITE:gray(176),i==section,102);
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

    int[] render(int section, int level, int focus, int artist, int activeAlbum,
                 int selectedTrack, int playing, int progress, int mode) {
        long now=System.nanoTime();
        float dt=lastNanos==0?0.016f:Math.min(0.05f,(now-lastNanos)/1_000_000_000.0f);
        lastNanos=now;
        if (section!=oldSection || level!=oldLevel || focus!=oldFocus) {
            fadingSection=oldSection;
            glowStartNanos=now;
            oldFocus=focus;
        }
        if (section!=oldSection || level!=oldLevel) {
            oldSection=section; oldLevel=level;
            displayFocus=focus-(section==2&&level==1?1:0); intro=0;
        }
        displayFocus+=((focus-(section==2&&level==1?1:0))-displayFocus)*Math.min(1,dt*13);
        intro=Math.min(1,intro+dt*4.2f);
        glow=Math.min(1f, (now-glowStartNanos)/280_000_000f);
        animating=Math.abs((focus-(section==2&&level==1?1:0))-displayFocus)>0.012f || intro<1 || glow<1;

        canvas.drawColor(0xff080b10);
        paint.setStyle(Paint.Style.FILL);
        paint.setShader(new LinearGradient(0,0,WIDTH,HEIGHT,
            0xff202934,0xff080a0e,Shader.TileMode.CLAMP));
        canvas.drawRect(0,0,WIDTH,HEIGHT,paint); paint.setShader(null);
        box(0,0,WIDTH,3,0,0xffe4edf3);
        text("COMAND  /  MUSIC",17,35,19,Color.WHITE,true,275);
        navigation(section);
        box(164,53,464,235,18,0xff111922);
        if (section==2 && level==0) artists(focus);
        else if (section!=3 && (section==2?level==2:level==1))
            tracks(activeAlbum,focus);
        else albums(section==3?1:section,artist,section==3?0:focus);
        nowPlaying(activeAlbum,selectedTrack,progress,playing!=0,section==3);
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
        if (intro<1)
            box(164,53,464,235,18,Color.argb((int)((1-intro)*100),3,7,12));
        int[] pixels=new int[WIDTH*HEIGHT];
        bitmap.getPixels(pixels,0,WIDTH,0,0,WIDTH,HEIGHT);
        return pixels;
    }
}
