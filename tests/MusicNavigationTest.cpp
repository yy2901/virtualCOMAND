#include "../src/MusicNavigation.h"
#include <cassert>

int main() {
    MusicNavigation nav;
    assert(nav.section == 1 && nav.Count() == 9);
    assert(nav.Select() && nav.level == 1 && nav.activeAlbum == 5);
    assert(nav.Count() == 6); // Sad But Ambitious: five tracks plus Back.
    assert(nav.MoveFocus(3) && nav.Select() && nav.selectedTrack == 2);
    assert(nav.section == 3 && nav.progress == 0 && !nav.playing);
    assert(nav.Select() && nav.playing);
    assert(nav.MoveFocus(1) && nav.progress == 40);
    assert(nav.SwipeSection(1, 0) && nav.selectedTrack == 3 && !nav.playing);
    assert(nav.SwipeSection(1, 0) && nav.selectedTrack == 4);
    assert(nav.SwipeSection(1, 0) && nav.selectedTrack == 0);
    assert(nav.SwipeSection(0, -1) && nav.section == 1 && nav.level == 0);
    assert(nav.MoveFocus(1) && nav.Select() && nav.activeAlbum == 3);
    assert(nav.Count() == 11); // Cascade EP is reachable.
    assert(nav.SwipeSection(1, 0) && nav.section == 2);
    assert(nav.Count() == 3);
    assert(nav.MoveFocus(1) && nav.Select() && nav.artist == 1);
    assert(nav.MoveFocus(1) && nav.Select() && nav.activeAlbum == 3);
    assert(nav.SwipeSection(0, 1) && nav.section == 3);
    assert(nav.SwipeSection(0, -1) && nav.section == 2);
    assert(MusicNavigation::HasAudio(8, 1));
    assert(MusicNavigation::HasAudio(3, 6));
    assert(!MusicNavigation::HasAudio(3, 10));
    assert(nav.OpenSection(3) && nav.section == 3 && nav.focus == 0);
    assert(nav.OpenSection(1) && nav.section == 1 && nav.level == 0);
}
