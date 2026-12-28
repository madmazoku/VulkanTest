#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <vector>

namespace vt
{
// A touch sequence belongs to the field only when both fingers started there on the same touchscreen.
class PinchZoom
{
  public:
    void down(std::uint64_t device, std::uint64_t finger, glm::vec2 pixels, bool onField)
    {
        if (find(device, finger) != contacts_.end())
            return;
        contacts_.push_back({device, finger, pixels});
        blocked_ |= !onField || contacts_.size() > 2 || device != contacts_.front().device;
        if (blocked_)
            logScale_ = 0;
        if (!blocked_ && contacts_.size() == 2)
            span_ = separation();
    }

    void move(std::uint64_t device, std::uint64_t finger, glm::vec2 pixels)
    {
        auto contact = find(device, finger);
        if (contact == contacts_.end())
            return;
        contact->pixels = pixels;
        if (blocked_ || contacts_.size() != 2)
            return;
        const float current = separation();
        // Finger positions can coincide when the user touches down or crosses over.
        constexpr float shortestSpan = 8; // Pixels.
        if (span_ >= shortestSpan && current >= shortestSpan)
            logScale_ += std::log(current / span_);
        span_ = current;
    }

    void up(std::uint64_t device, std::uint64_t finger, bool cancelled)
    {
        auto contact = find(device, finger);
        if (contact == contacts_.end())
            return;
        contacts_.erase(contact);
        if (cancelled)
            logScale_ = 0;
        blocked_ = !contacts_.empty();
    }

    float takeFactor()
    {
        const float factor = std::exp(logScale_);
        logScale_ = 0;
        return factor;
    }

    void reset()
    {
        contacts_.clear();
        blocked_ = false;
        span_ = logScale_ = 0;
    }

  private:
    struct Contact
    {
        std::uint64_t device, finger;
        glm::vec2 pixels;
    };
    std::vector<Contact>::iterator find(std::uint64_t device, std::uint64_t finger)
    {
        return std::find_if(contacts_.begin(), contacts_.end(),
                            [&](const Contact& c) { return c.device == device && c.finger == finger; });
    }
    float separation() const
    {
        return glm::distance(contacts_[0].pixels, contacts_[1].pixels);
    }
    std::vector<Contact> contacts_;
    float span_ = 0, logScale_ = 0;
    bool blocked_ = false;
};
} // namespace vt
