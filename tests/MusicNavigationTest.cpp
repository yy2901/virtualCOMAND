#include "../src/MusicNavigation.h"
#include <cassert>

int main() {
    MusicNavigation nav;
    assert(nav.Count() == 5);
    assert(nav.MoveFocus(2) && nav.focus == 2);
    assert(nav.Select() && nav.level == 1 && nav.activeAlbum == 2);
    assert(nav.Count() == 5); // Four tracks plus Back.
    assert(nav.MoveFocus(3) && nav.Select() && nav.selectedTrack == 2);
    assert(nav.section == 3 && nav.focus == 1 && !nav.playing);
    assert(nav.Select() && nav.playing);
    assert(nav.MoveFocus(1) && nav.Select() && nav.selectedTrack == 3);
    assert(nav.Select() && nav.selectedTrack == 0); // Next wraps at album end.
    assert(nav.MoveFocus(-2) && nav.Select() && nav.selectedTrack == 3);
    assert(nav.MoveFocus(1) && nav.Select() && !nav.playing);
    assert(nav.SwipeSection(0, -1) && nav.section == 1 && nav.level == 0);
    assert(nav.Count() == 3 && nav.focus == 0);
    assert(nav.SwipeSection(0, 1) && nav.section == 3);
    assert(nav.Count() == 3);
    assert(nav.SwipeSection(-1, 0) && nav.section == 2 && nav.Count() == 2);
    assert(nav.MoveFocus(10) && nav.focus == 1);
    assert(nav.Select() && nav.activeAlbum == 4 && nav.Count() == 10);
    assert(nav.Select() && nav.level == 0 && nav.focus == 1);
}
