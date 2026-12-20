#include "rng.hpp"

#include <cstdint>
#include <stdexcept>

Rng::Rng(std::uint64_t seed) noexcept : state_(seed) {}

std::uint64_t Rng::next() noexcept {
    state_ += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = state_;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

std::size_t Rng::uniformIndex(std::size_t n) {
    if (n == 0) {
        throw std::invalid_argument("Rng::uniformIndex requires n > 0");
    }
    if (n == 1) {
        return 0;
    }
    const std::uint64_t bound = static_cast<std::uint64_t>(n);
    // Reject values in the biased tail: keep r >= (2^64 - bound) % bound.
    const std::uint64_t threshold = (std::uint64_t{0} - bound) % bound;
    std::uint64_t value = 0;
    do {
        value = next();
    } while (value < threshold);
    return static_cast<std::size_t>(value % bound);
}
