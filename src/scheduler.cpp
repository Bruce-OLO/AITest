#include "scheduler.hpp"

TickScheduler::TickScheduler(std::chrono::milliseconds interval) noexcept
    : interval_(interval) {}

void TickScheduler::reset(std::chrono::steady_clock::time_point now) noexcept {
    deadline_ = now + interval_;
}

void TickScheduler::stop() noexcept {
    deadline_.reset();
}

bool TickScheduler::due(std::chrono::steady_clock::time_point now) noexcept {
    if (!deadline_.has_value()) {
        return false;
    }
    if (now < *deadline_) {
        return false;
    }
    deadline_ = now + interval_;
    return true;
}

std::optional<std::chrono::milliseconds> TickScheduler::untilNext(
    std::chrono::steady_clock::time_point now) const noexcept {
    if (!deadline_.has_value()) {
        return std::nullopt;
    }
    if (now >= *deadline_) {
        return std::chrono::milliseconds(0);
    }
    const auto remaining = *deadline_ - now;
    auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(remaining);
    if (milliseconds < remaining) {
        // Round up so poll() never wakes slightly before the deadline and spins.
        milliseconds += std::chrono::milliseconds(1);
    }
    return milliseconds;
}
