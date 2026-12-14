package com.oculus;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;

/** Draws the XR music panel into the existing 640 x 400 OpenGL UI texture. */
final class MusicPanelRenderer {
    static final int WIDTH = 640;
    static final int HEIGHT = 400;
    private static final String[] SECTIONS = {
        "Listen Now", "For You", "Library", "Search", "Radio",
        "Recently Played", "Playlists", "Albums", "Artists", "Songs",
        "Favorites", "Made for You", "New Music", "Top Charts", "Settings"
    };

    private final Bitmap bitmap = Bitmap.createBitmap(WIDTH, HEIGHT, Bitmap.Config.ARGB_8888);
    private final Canvas canvas = new Canvas(bitmap);
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Typeface regular;
    private final Typeface semibold;

    MusicPanelRenderer(Context context) {
        Typeface font;
        try {
            font = Typeface.createFromAsset(context.getAssets(), "fonts/WorkSans-Regular.ttf");
        } catch (RuntimeException missingAsset) {
            font = Typeface.create("sans-serif", Typeface.NORMAL);
        }
        regular = font;
        semibold = Typeface.create(font, Typeface.BOLD);
    }

    private void box(float x, float y, float w, float h, float radius, int color) {
        paint.setShader(null);
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(color);
        canvas.drawRoundRect(new RectF(x, y, x + w, y + h), radius, radius, paint);
    }

    private void text(String value, float x, float baseline, float size, int color, boolean bold) {
        paint.setShader(null);
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(color);
        paint.setTypeface(bold ? semibold : regular);
        paint.setTextSize(size);
        canvas.drawText(value, x, baseline, paint);
    }

    private static int rgb(int r, int g, int b) { return Color.rgb(r, g, b); }

    int[] render(int focus, int selected, int mode) {
        canvas.drawColor(rgb(9, 12, 21));
        box(0, 0, WIDTH, 4, 0, rgb(205, 255, 120));
        text("COMAND", 24, 34, 18, rgb(242, 248, 244), true);
        text("MUSIC", 132, 34, 13, rgb(165, 183, 188), false);
        box(436, 14, 179, 28, 14, rgb(37, 45, 52));
        text("APPLE MUSIC  /  SETUP", 450, 33, 11, rgb(206, 226, 218), true);

        paint.setShader(new LinearGradient(24, 59, 218, 202,
            rgb(49, 82, 106), rgb(86, 49, 113), Shader.TileMode.CLAMP));
        canvas.drawRoundRect(new RectF(24, 58, 218, 202), 18, 18, paint);
        paint.setShader(null);
        text("YOUR", 39, 109, 24, Color.WHITE, true);
        text("MUSIC", 39, 140, 30, Color.WHITE, true);
        text("IN REACH", 39, 164, 15, rgb(228, 241, 231), false);
        for (int i = 0; i < 5; ++i) {
            box(39 + i * 19, 179 - (i % 3) * 5, 10, 12 + (i % 3) * 5,
                5, rgb(205, 255, 120));
        }

        box(230, 58, 386, 144, 18, rgb(28, 35, 48));
        text("NOW PLAYING", 249, 84, 11, rgb(171, 190, 195), true);
        text("Connect Apple Music", 249, 119, 22, rgb(246, 250, 244), true);
        text("Sign in to see your library and play songs.", 249, 143,
            12, rgb(176, 193, 195), false);
        box(249, 159, 148, 29, 14, rgb(205, 255, 120));
        text("SETUP REQUIRED", 262, 179, 11, rgb(25, 38, 34), true);

        text("BROWSE", 24, 231, 14, rgb(241, 247, 242), true);
        text("Use wheel, pad or dial to move focus", 112, 231, 11,
            rgb(146, 165, 171), false);
        for (int i = 0; i < SECTIONS.length; ++i) {
            int col = i % 5, row = i / 5;
            int x = 24 + col * 120, y = 246 + row * 46;
            boolean focused = i == focus;
            boolean chosen = i == selected;
            box(x, y, 112, 39, 9, focused ? rgb(205, 255, 120)
                : chosen ? rgb(74, 102, 86) : rgb(37, 47, 61));
            if (focused) box(x + 2, y + 2, 108, 35, 7, rgb(35, 57, 54));
            text(SECTIONS[i], x + 9, y + 25, SECTIONS[i].length() > 13 ? 10 : 11,
                focused ? Color.WHITE : rgb(216, 229, 225), focused);
        }
        text(selected >= 0 && selected < SECTIONS.length
                 ? "Selected: " + SECTIONS[selected] + "  ·  Connect to load content"
                 : "Apple Music account is not connected yet",
             24, 394, 11, rgb(164, 184, 187), false);

        int[] pixels = new int[WIDTH * HEIGHT];
        bitmap.getPixels(pixels, 0, WIDTH, 0, 0, WIDTH, HEIGHT);
        return pixels;
    }
}
