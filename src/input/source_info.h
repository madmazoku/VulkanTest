#pragma once

#include "input/input_frame.h"

namespace vt
{
// What the interface says about one kind of input.
struct SourceInfo
{
    const char* name;
    const char* tiltHint;
    const char* bindings; // Everything apart from the tilt.
};

const SourceInfo& sourceInfo(InputSource source);
} // namespace vt
