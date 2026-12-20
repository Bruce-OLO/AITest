#ifndef SNAKE_RNG_HPP
#define SNAKE_RNG_HPP

#include <cstddef>
#include <cstdint>

// Deterministic SplitMix64 generator. The sequence is fully specified by this
// implementation and does not depend on standard library distributions.
class Rng {
public:
    explicit Rng(std::uint64_t seed) noexcept;

    std::uint64_t next() noexcept;

    // Uniformly selects an index in [0, n) using rejection sampling.
    // Precondition: n > 0. Throws std::invalid_argument when n == 0.
    std::size_t uniformIndex(std::size_t n);

private:
    std::uint64_t state_;
};

#endif  // SNAKE_RNG_HPP
