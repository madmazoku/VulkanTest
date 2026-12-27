#include "level/altar_runes.h"
#include <utility>

namespace vt
{
AltarRunePhrases altarRunePhrases(std::optional<std::uint32_t> layoutSeed)
{
    const std::uint32_t baseSeed = layoutSeed.value_or(0x1D20042Au);
    auto nextWord = [](std::uint32_t& state) -> std::uint32_t
    {
        state += 0x9E3779B9u;
        std::uint32_t z = state;
        z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
        z = (z ^ (z >> 13)) * 0xC2B2AE35u;
        return z ^ (z >> 16);
    };
    AltarRunePhrases result{};
    for (std::size_t site = 0; site < result.size(); ++site)
    {
        for (std::uint32_t attempt = 0;; ++attempt)
        {
            std::uint32_t state =
                baseSeed ^ (static_cast<std::uint32_t>(site + 1) * 0x6C8E9CF5u) ^ (attempt * 0x27D4EB2Du);
            std::array<std::uint8_t, elderFutharkCount> deck{};
            for (std::size_t i = 0; i < deck.size(); ++i)
                deck[i] = static_cast<std::uint8_t>(i);
            for (std::size_t i = 0; i < altarRuneSlots; ++i)
            {
                const std::size_t pick = i + (nextWord(state) % (deck.size() - i));
                std::swap(deck[i], deck[pick]);
                result[site][i] = deck[i];
            }
            bool duplicate = false;
            for (std::size_t prev = 0; prev < site; ++prev)
                duplicate |= result[prev] == result[site];
            if (!duplicate)
                break;
        }
    }
    return result;
}
} // namespace vt
