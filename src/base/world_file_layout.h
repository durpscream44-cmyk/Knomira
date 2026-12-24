// Copyright (C) 2026 Knomira contributors.
// Fixed-width records written by IO::saveWorld using QDataStream.
#pragma once

#include <cstdint>
#include <limits>

namespace Knomira::WorldFile {
// flags (8), wall/floor types and materials (8), six byte fields (6),
// embedded material (2), and three sprite IDs (12).
inline constexpr std::int64_t TileRecordBytes = 36;

// Tile indexing and the existing world loader use signed int dimensions
// and products. Reject invalid or overflowing dimensions before allocating.
constexpr std::int64_t tileCount(int x, int y, int z) {
    if (x <= 0 || y <= 0 || z <= 0 ||
        x > 65535 || y > 65535 || z > 65535)
        return 0;
    std::int64_t count = 1;
    const int dimensions[] = {x, y, z};
    for (int dimension : dimensions) {
        if (count > std::numeric_limits<int>::max() / dimension)
            return 0;
        count *= dimension;
    }
    return count;
}

constexpr bool validSize(int x, int y, int z, std::int64_t bytes) {
    const auto count = tileCount(x, y, z);
    return count > 0 && bytes == count * TileRecordBytes;
}
}
