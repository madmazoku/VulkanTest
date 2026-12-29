#pragma once

#include <algorithm>
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

namespace vt
{
// Something that happened in the world. Each kind of event is a class derived from this one: it carries
// its own data and is declared next to the code that sends it.
class GameEvent
{
  public:
    virtual ~GameEvent() = default;
};

// The events of one or several simulation steps, in the order they were added.
// The container knows no particular kind, so a new event changes neither this class nor the functions
// that pass it on.
class StepEvents
{
  public:
    template <typename Event> void add(Event event)
    {
        events_.push_back(std::make_shared<const Event>(std::move(event)));
    }
    void append(const StepEvents& later)
    {
        events_.insert(events_.end(), later.events_.begin(), later.events_.end());
    }

    // Calls visit(const Event&) for every event of this class. each<GameEvent> visits them all.
    template <typename Event, typename Visitor> void each(Visitor&& visit) const
    {
        for (const auto& stored : events_)
            if (const auto* event = dynamic_cast<const Event*>(stored.get()))
                visit(*event);
    }
    template <typename Event> std::size_t count() const
    {
        std::size_t result = 0;
        each<Event>([&](const Event&) { ++result; });
        return result;
    }
    template <typename Event> bool has() const
    {
        return std::any_of(events_.begin(), events_.end(), [](const auto& event)
                           { return dynamic_cast<const Event*>(event.get()) != nullptr; });
    }

  private:
    std::vector<std::shared_ptr<const GameEvent>> events_; // Shared by copies; events never change.
};
} // namespace vt
