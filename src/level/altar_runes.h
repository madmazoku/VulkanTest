#pragma once

#include "shared/board_constants.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace vt
{
inline constexpr std::size_t elderFutharkCount = 24;
inline constexpr std::size_t altarRuneSlots = gpu::runeSlotCount;
using AltarRunePhrase = std::array<std::uint8_t, altarRuneSlots>;
using AltarRunePhrases = std::array<AltarRunePhrase, gpu::altarSiteCount>;

// Choose a distinct 12-rune sequence per altar from the layout seed and stable
// site identity, independent of mesh generation or physics settings.
AltarRunePhrases altarRunePhrases(std::optional<std::uint32_t> layoutSeed);
} // namespace vt
