#pragma once

#include <algorithm>

// Four CarPlay-style destinations. Cover Flow exists only at the album level.
struct MusicNavigation {
    int section = 0;          // Featured, Marc Brauner, Kaikobad, Now Playing
    int level = 0;            // 0: albums, 1: tracks
    int focus = 0;
    int activeAlbum = -1;
    int selectedTrack = -1;
    bool playing = false;

    static int AlbumFor(int section, int index) {
        static constexpr int albums[3][5] = {
            {0, 1, 2, 3, 4}, {0, 1, 2, -1, -1}, {3, 4, -1, -1, -1}};
        if (section < 0 || section > 2 || index < 0 || index >= 5) return -1;
        return albums[section][index];
    }

    static int TrackCount(int album) {
        static constexpr int counts[5] = {3, 4, 4, 10, 9};
        return album >= 0 && album < 5 ? counts[album] : 0;
    }

    int Count() const {
        if (section == 3) return 3; // Previous, play/pause, next.
        if (level == 1) return TrackCount(activeAlbum) + 1; // Back row.
        static constexpr int counts[3] = {5, 3, 2};
        return counts[section];
    }

    bool SwipeSection(int horizontal, int vertical) {
        const int col = section % 2, row = section / 2;
        const int next = std::clamp(row + vertical, 0, 1) * 2 +
                         std::clamp(col + horizontal, 0, 1);
        if (next == section) return false;
        section = next;
        level = 0;
        focus = 0;
        return true;
    }

    bool MoveFocus(int delta) {
        if (delta == 0) return false;
        const int next = std::clamp(focus + delta, 0, Count() - 1);
        if (next == focus) return false;
        focus = next;
        return true;
    }

    bool Select() {
        if (section == 3) {
            if (activeAlbum < 0 || selectedTrack < 0) return false;
            if (focus == 0)
                selectedTrack = (selectedTrack + TrackCount(activeAlbum) - 1) %
                                TrackCount(activeAlbum);
            else if (focus == 1) playing = !playing;
            else selectedTrack = (selectedTrack + 1) % TrackCount(activeAlbum);
            return true;
        }
        if (level == 0) {
            activeAlbum = AlbumFor(section, focus);
            if (activeAlbum < 0) return false;
            level = 1;
            focus = 0;
            return true;
        }
        if (focus == 0) {
            level = 0;
            for (int i = 0; i < Count(); ++i) {
                if (AlbumFor(section, i) == activeAlbum) { focus = i; break; }
            }
            return true;
        }
        selectedTrack = focus - 1;
        section = 3;
        level = 0;
        focus = 1;
        playing = false;
        return true;
    }
};
