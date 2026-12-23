#include "../src/MagazineVisualState.h"
#include <cassert>

int main() {
    hazeMagazineVisual::Sequence sequence;
    assert(!sequence.detached(0, true));
    sequence.mark(1, true);
    assert(sequence.detached(1, true));
    assert(!sequence.detached(1, false));
    assert(!sequence.detached(2, true));
    sequence.mark(1, false);
    assert(!sequence.detached(1, true));
    sequence.mark(1, true);
    assert(!sequence.detached(1, true));
    sequence.mark(2, false);
    sequence.mark(2, true);
    assert(!sequence.detached(2, true));
    sequence.mark(3, true);
    assert(sequence.detached(3, true));
}
