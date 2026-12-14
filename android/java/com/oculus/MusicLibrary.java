package com.oculus;

/** Offline metadata mock. Artwork is drawn locally; no audio or artist image is bundled. */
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

    static final String[] SECTIONS = {"Home", "Marc Brauner", "Kaikobad", "Now Playing"};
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
            "Turn Echo (Vocal Version)", "Turn Echo (Slowed Version)")
    };

    static int albumIndex(int section, int focus) {
        int[][] sections = {{0, 1, 2, 3, 4}, {0, 1, 2}, {3, 4}};
        return section >= 0 && section < sections.length &&
               focus >= 0 && focus < sections[section].length
            ? sections[section][focus] : -1;
    }

    private MusicLibrary() {}
}
