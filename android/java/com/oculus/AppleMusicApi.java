package com.oculus;

import android.content.Context;
import org.json.JSONObject;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;

/** Apple Music API transport. The packaged JWT is public; the signing key stays off device. */
final class AppleMusicApi {
    private final String developerToken;
    private final long expires;

    AppleMusicApi(Context context) {
        String token = null;
        long expiry = 0;
        try (InputStream input = context.getAssets().open("music_config.json")) {
            JSONObject config = new JSONObject(read(input));
            token = config.getString("developerToken");
            expiry = config.getLong("expires");
        } catch (Exception error) {
            android.util.Log.w("VirtualCOMAND", "Apple Music developer token unavailable");
        }
        developerToken = token;
        expires = expiry;
    }

    boolean isConfigured() {
        return developerToken != null && System.currentTimeMillis() / 1000 < expires;
    }

    String developerToken() { return isConfigured() ? developerToken : null; }

    JSONObject get(String path, String musicUserToken) throws Exception {
        if (!isConfigured()) throw new IllegalStateException("Apple Music developer token missing or expired");
        if (!path.startsWith("v1/") || path.contains("..") || path.contains("://"))
            throw new IllegalArgumentException("Invalid Apple Music API path");
        HttpURLConnection connection = (HttpURLConnection)
            new URL("https://api.music.apple.com/" + path).openConnection();
        connection.setRequestMethod("GET");
        connection.setUseCaches(false); // Personal library responses stay off disk.
        connection.setRequestProperty("Authorization", "Bearer " + developerToken);
        if (musicUserToken != null && !musicUserToken.isEmpty())
            connection.setRequestProperty("Music-User-Token", musicUserToken);
        connection.setConnectTimeout(8000);
        connection.setReadTimeout(8000);
        try {
            int code = connection.getResponseCode();
            InputStream stream = code < 400 ? connection.getInputStream() : connection.getErrorStream();
            String body;
            if (stream == null) body = "";
            else try (InputStream response = stream) { body = read(response); }
            if (code < 200 || code >= 300)
                throw new java.io.IOException("Apple Music API HTTP " + code + ": " + body);
            return new JSONObject(body);
        } finally {
            connection.disconnect();
        }
    }

    private static String read(InputStream input) throws Exception {
        ByteArrayOutputStream output = new ByteArrayOutputStream();
        byte[] buffer = new byte[8192];
        int count;
        while ((count = input.read(buffer)) != -1) output.write(buffer, 0, count);
        return output.toString(StandardCharsets.UTF_8.name());
    }
}
