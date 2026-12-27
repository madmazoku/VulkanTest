#pragma once

#include <stdexcept>

namespace vt
{
// This layout cannot become a board: a value is out of range, things have no room beside each other,
// or the outlines defeat the mesh builder. Another layout may work. Mistakes in the code use other types.
struct BoardError : std::runtime_error
{
    using std::runtime_error::runtime_error;
};
} // namespace vt
