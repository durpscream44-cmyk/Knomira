// Regression checks for the fixed-width world.dat layout.
#include "../../src/base/world_file_layout.h"
#include <cstdio>
#include <limits>

int main() {
    using namespace Knomira::WorldFile;
    static_assert(TileRecordBytes == 36);
    static_assert(tileCount(64, 64, 130) == 532480);
    static_assert(validSize(2, 3, 4, 864));
    static_assert(!validSize(2, 3, 4, 863));
    static_assert(!validSize(2, 3, 4, 865));
    const bool ok = !validSize(0, 3, 4, 0) &&
        !validSize(-1, 3, 4, 36) &&
        !validSize(65536, 1, 1, 36) &&
        !validSize(65535, 65535, 65535, 36) &&
        !validSize(std::numeric_limits<int>::max(), 2, 2, 36) &&
        !validSize(1, 1, 1, -1);
    if (!ok) {
        std::fprintf(stderr, "Invalid world layout was accepted\n");
        return 1;
    }
    std::puts("World file layout checks passed");
    return 0;
}
