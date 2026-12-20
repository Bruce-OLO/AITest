#ifndef SNAKE_GAME_HPP
#define SNAKE_GAME_HPP

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>

#include "rng.hpp"

enum class Direction { Up, Down, Left, Right };
enum class Phase { Ready, Running, Paused, Lost, Won };

struct Point {
    int x = 0;
    int y = 0;
};

inline bool operator==(const Point& a, const Point& b) noexcept {
    return a.x == b.x && a.y == b.y;
}

inline bool operator!=(const Point& a, const Point& b) noexcept {
    return !(a == b);
}

struct Config {
    int width = 20;
    int height = 15;
    int tickMs = 150;
    int initialLength = 3;
    int initialHeadX = 11;
    int initialHeadY = 7;
    Direction initialDirection = Direction::Right;
    int pointsPerFood = 10;
};

struct GameState {
    // Head is at the front, tail at the back.
    std::deque<Point> snake;
    Direction direction = Direction::Right;
    // At most one direction change waiting for the next tick.
    std::optional<Direction> pendingDirection;
    std::optional<Point> food;
    int score = 0;
    Phase phase = Phase::Ready;
};

// Pure game rules: no terminal, time or I/O dependencies.
class Game {
public:
    explicit Game(std::uint64_t seed, Config cfg = {});

    // Test-only factory to inject a concrete state without simulating ticks.
    static Game fromState(GameState state, std::uint64_t seed, Config cfg = {});

    const GameState& state() const noexcept { return state_; }
    const Config& config() const noexcept { return cfg_; }

    void start();                          // Ready -> Running
    void togglePause();                    // Running <-> Paused
    void requestDirection(Direction d);    // Only accepted while Running
    void tick();                           // Advances exactly one cell while Running
    void restart();                        // Lost/Won -> Ready (fresh game)
    void clearPending() noexcept;          // Drops any unfinished turn request

private:
    void resetToReady();
    std::optional<Point> spawnFood();

    Config cfg_;
    GameState state_;
    Rng rng_;
};

#endif  // SNAKE_GAME_HPP
