#ifndef SNAKE_SCHEDULER_HPP
#define SNAKE_SCHEDULER_HPP

#include <chrono>
#include <optional>

// Tick deadline tracker driven entirely by caller-supplied timestamps.
// It never sleeps and never catches up on missed ticks.
class TickScheduler {
public:
    explicit TickScheduler(std::chrono::milliseconds interval) noexcept;

    void reset(std::chrono::steady_clock::time_point now) noexcept;
    void stop() noexcept;

    // Returns true when now has reached the deadline and schedules the next
    // deadline at now + interval (late arrivals do not add extra ticks).
    bool due(std::chrono::steady_clock::time_point now) noexcept;

    // Time remaining until the next deadline, rounded up to whole ms.
    // Returns nullopt when stopped and 0ms when already due.
    std::optional<std::chrono::milliseconds> untilNext(
        std::chrono::steady_clock::time_point now) const noexcept;

    bool active() const noexcept { return deadline_.has_value(); }

private:
    std::chrono::milliseconds interval_;
    std::optional<std::chrono::steady_clock::time_point> deadline_;
};

#endif  // SNAKE_SCHEDULER_HPP
