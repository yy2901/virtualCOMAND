package com.oculus;

/** Offline album metadata and locally bundled covers. Only Xeno Tone has audio. */
final class MusicLibrary {
    static final class Album {
        final String title, artist, year, source;
        final String[] tracks;
        final int topColor, bottomColor;

        Album(String title, String artist, String year, String source,
              int topColor, int bottomColor, String... tracks) {
            this.title = title;
            this.artist = artist;
            this.year = year;
            this.source = source;
            this.topColor = topColor;
            this.bottomColor = bottomColor;
            this.tracks = tracks;
        }
    }

    static final String[] SECTIONS = {"Playlists", "Albums", "Artists", "Now Playing"};
    static final String[] ARTISTS = {"Marc Brauner", "Kaikobad", "no_4mat"};
    static final Album[] ALBUMS = {
        new Album("Comin' Through", "Marc Brauner", "2025",
            "https://marcbrauner.bandcamp.com/album/comin-through-ep",
            0xffec6b4e, 0xff71335c,
            "Comin' Through", "Waterfall", "I Don't Know"),
        new Album("Radiant EP", "Marc Brauner", "2025",
            "https://marcbrauner.bandcamp.com/album/radiant-ep",
            0xffffc26e, 0xff8e4554,
            "Radiant", "It's Alright", "Show Me How", "Floaty"),
        new Album("Sketchy Sidewalks", "Marc Brauner", "2024",
            "https://marcbrauner.bandcamp.com/album/sketchy-sidewalks-ep",
            0xff6c8ca5, 0xff293a60,
            "Sketchy Sidewalks", "Ghetto Birds", "So Hot", "Breakthrough"),
        new Album("Cascade EP", "Kaikobad", "2026",
            "https://kaikobad.bandcamp.com/album/cascade-ep",
            0xff8bd9c0, 0xff256d89,
            "Seeing Everything", "Overture", "Before Today", "18 Months",
            "Another Life", "Freshwater", "Cascade", "Talk To Me",
            "Freshwater (Slowed Version)", "Cascade (Slowed Version)"),
        new Album("Turn Echo EP", "Kaikobad", "2025",
            "https://kaikobad.bandcamp.com/album/turn-echo-ep",
            0xffc4a6ef, 0xff525b9c,
            "Walking Wounded", "Over 2019", "Anywhere", "Afterimage",
            "Turn Echo", "Open Paradise", "Afterimage (Slowed Version)",
            "Turn Echo (Vocal Version)", "Turn Echo (Slowed Version)"),
        new Album("Sad But Ambitious EP", "Marc Brauner", "2019",
            "https://houseumrecords.bandcamp.com/album/sad-but-ambitious-ep",
            0xff555555, 0xff222222,
            "He Said It", "Reach For You", "Sad But Ambitious", "In A Dream",
            "No Title Yet"),
        new Album("Patience EP", "Marc Brauner", "2021",
            "https://marcbrauner.bandcamp.com/album/patience-ep",
            0xff555555, 0xff222222,
            "Your Heart", "Optimist", "Be Patient", "Faster", "In Love"),
        new Album("Beer & Breakbeat", "Marc Brauner", "2020",
            "https://marcbrauner.bandcamp.com/album/beer-breakbeat",
            0xff555555, 0xff222222,
            "I Can't Forget You", "Beer & Breakbeat", "This Is For",
            "Shake", "This Is For (Moodrich Remix)"),
        new Album("City Boy", "no_4mat", "2020",
            "https://no4mat.bandcamp.com/album/city-boy-artist-edition",
            0xff555555, 0xff222222,
            "ResistenZ", "Xeno Tone", "XistenZ")
    };

    static int albumIndex(int section, int focus, int artist) {
        int[] order = {5, 3, 8, 0, 1, 2, 4, 6, 7};
        int[][] artists = {{5, 0, 1, 2, 6, 7}, {3, 4}, {8}};
        if (focus < 0) return -1;
        if (section < 2) return focus < order.length ? order[focus] : -1;
        if (section == 2 && artist >= 0 && artist < artists.length)
            return focus < artists[artist].length ? artists[artist][focus] : -1;
        return -1;
    }

    private MusicLibrary() {}
}
