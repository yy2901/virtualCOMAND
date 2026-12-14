#pragma once

#include <algorithm>

// Playlists, Albums and Artists share the upper area. Now Playing fills the bottom.
struct MusicNavigation {
    int section = 1;
    int previousSection = 1;
    int level = 0; // Album sections: covers/tracks. Artists: artists/covers/tracks.
    int focus = 0;
    int artist = 0;
    int activeAlbum = -1;
    int selectedTrack = -1;
    int progress = 0; // Per mille.
    bool playing = false;

    static constexpr int AlbumCount = 9;
    static int AlbumFor(int section, int index, int artist = 0) {
        static constexpr int order[] = {5, 3, 8, 0, 1, 2, 4, 6, 7};
        static constexpr int marc[] = {5, 0, 1, 2, 6, 7};
        static constexpr int kaiko[] = {3, 4};
        if (index < 0) return -1;
        if ((section == 0 || section == 1) && index < 9) return order[index];
        if (section == 2 && artist == 0 && index < 6) return marc[index];
        if (section == 2 && artist == 1 && index < 2) return kaiko[index];
        if (section == 2 && artist == 2 && index == 0) return 8;
        return -1;
    }

    static int TrackCount(int album) {
        static constexpr int counts[AlbumCount] = {3, 4, 4, 10, 9, 5, 5, 5, 3};
        return album >= 0 && album < AlbumCount ? counts[album] : 0;
    }
    static bool HasAudio(int album, int track) {
        return album >= 0 && album < AlbumCount && track >= 0 && track < TrackCount(album);
    }
    int AlbumCountHere() const {
        if (section != 2) return 9;
        return artist == 0 ? 6 : artist == 1 ? 2 : 1;
    }
    bool OnTracks() const { return section == 2 ? level == 2 : level == 1; }

    int Count() const {
        if (section == 3) return 1;
        if (OnTracks()) return TrackCount(activeAlbum) + 1;
        if (section == 2 && level == 0) return 3;
        return AlbumCountHere() + (section == 2 ? 1 : 0);
    }
    bool OpenSection(int target) {
        if (target < 0 || target > 3) return false;
        if (target != 3) previousSection = target;
        const bool changed = section != target || level != 0 || focus != 0;
        section = target; level = 0; focus = 0;
        return changed;
    }

    bool SwipeSection(int horizontal, int vertical) {
        if (section == 3) {
            if (horizontal) return SkipTrack(horizontal);
            if (vertical < 0) { section = previousSection; level = 0; focus = 0; return true; }
            return false;
        }
        if (vertical > 0) {
            previousSection = section; section = 3; level = 0; focus = 0; return true;
        }
        const int next = std::clamp(section + horizontal, 0, 2);
        if (next == section) return false;
        section = next;
        level = 0;
        focus = 0;
        return true;
    }

    bool SkipTrack(int direction) {
        const int count = TrackCount(activeAlbum);
        if (count == 0 || selectedTrack < 0 || !direction) return false;
        selectedTrack = (selectedTrack + (direction > 0 ? 1 : count - 1)) % count;
        progress = 0;
        playing = false;
        return true;
    }

    bool MoveFocus(int delta) {
        if (delta == 0) return false;
        if (section == 3) {
            const int next = std::clamp(progress + delta * 40, 0, 1000);
            if (next == progress) return false;
            progress = next;
            return true;
        }
        const int next = std::clamp(focus + delta, 0, Count() - 1);
        if (next == focus) return false;
        focus = next;
        return true;
    }

    bool Select() {
        if (section == 3) {
            if (activeAlbum < 0 || selectedTrack < 0) return false;
            playing = !playing;
            return true;
        }
        if (section == 2 && level == 0) {
            artist = focus; level = 1; focus = 0; return true;
        }
        if (!OnTracks()) {
            if (section == 2 && focus == 0) { level = 0; focus = artist; return true; }
            activeAlbum = AlbumFor(section, focus - (section == 2 ? 1 : 0), artist);
            if (activeAlbum < 0) return false;
            level = section == 2 ? 2 : 1;
            focus = 0;
            return true;
        }
        if (focus == 0) {
            level = section == 2 ? 1 : 0;
            for (int i = 0; i < AlbumCountHere(); ++i) {
                if (AlbumFor(section, i, artist) == activeAlbum) {
                    focus = i + (section == 2 ? 1 : 0); break;
                }
            }
            return true;
        }
        selectedTrack = focus - 1;
        previousSection = section;
        section = 3;
        level = 0;
        focus = 0;
        progress = 0;
        playing = false;
        return true;
    }
};
