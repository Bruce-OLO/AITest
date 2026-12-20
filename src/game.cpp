#include "game.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace {

bool isOpposite(Direction a, Direction b) noexcept {
    return (a == Direction::Up && b == Direction::Down) ||
           (a == Direction::Down && b == Direction::Up) ||
           (a == Direction::Left && b == Direction::Right) ||
           (a == Direction::Right && b == Direction::Left);
}

Point delta(Direction d) noexcept {
    switch (d) {
        case Direction::Up:
            return {0, -1};
        case Direction::Down:
            return {0, 1};
        case Direction::Left:
            return {-1, 0};
        case Direction::Right:
            return {1, 0};
    }
    return {0, 0};
}

}  // namespace

Game::Game(std::uint64_t seed, Config cfg) : cfg_(cfg), rng_(seed) {
    resetToReady();
}

Game Game::fromState(GameState state, std::uint64_t seed, Config cfg) {
    Game game(seed, cfg);
    game.state_ = std::move(state);
    game.rng_ = Rng(seed);
    return game;
}

void Game::resetToReady() {
    state_ = GameState{};
    state_.direction = cfg_.initialDirection;
    state_.phase = Phase::Ready;
    state_.score = 0;
    state_.pendingDirection.reset();

    const Point step = delta(cfg_.initialDirection);
    Point cursor{cfg_.initialHeadX, cfg_.initialHeadY};
    const int length = std::max(1, cfg_.initialLength);
    for (int i = 0; i < length; ++i) {
        state_.snake.push_back(cursor);
        cursor.x -= step.x;
        cursor.y -= step.y;
    }
    state_.food = spawnFood();
}

std::optional<Point> Game::spawnFood() {
    const int width = std::max(0, cfg_.width);
    const int height = std::max(0, cfg_.height);
    std::vector<Point> freeCells;
    freeCells.reserve(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const Point candidate{x, y};
            bool occupied = false;
            for (const Point& segment : state_.snake) {
                if (segment == candidate) {
                    occupied = true;
                    break;
                }
            }
            if (!occupied) {
                freeCells.push_back(candidate);
            }
        }
    }
    if (freeCells.empty()) {
        return std::nullopt;
    }
    const std::size_t index = rng_.uniformIndex(freeCells.size());
    return freeCells[index];
}

void Game::start() {
    if (state_.phase != Phase::Ready) {
        return;
    }
    state_.pendingDirection.reset();
    state_.phase = Phase::Running;
}

void Game::togglePause() {
    if (state_.phase == Phase::Running) {
        state_.pendingDirection.reset();
        state_.phase = Phase::Paused;
    } else if (state_.phase == Phase::Paused) {
        state_.pendingDirection.reset();
        state_.phase = Phase::Running;
    }
}

void Game::requestDirection(Direction d) {
    if (state_.phase != Phase::Running) {
        return;
    }
    if (state_.pendingDirection.has_value()) {
        return;
    }
    if (d == state_.direction) {
        return;
    }
    if (isOpposite(d, state_.direction)) {
        return;
    }
    state_.pendingDirection = d;
}

void Game::clearPending() noexcept {
    state_.pendingDirection.reset();
}

void Game::tick() {
    if (state_.phase != Phase::Running) {
        return;
    }
    if (state_.snake.empty()) {
        return;
    }

    if (state_.pendingDirection.has_value()) {
        state_.direction = *state_.pendingDirection;
        state_.pendingDirection.reset();
    }

    const Point head = state_.snake.front();
    const Point step = delta(state_.direction);
    const Point next{head.x + step.x, head.y + step.y};

    if (next.x < 0 || next.x >= cfg_.width || next.y < 0 || next.y >= cfg_.height) {
        state_.phase = Phase::Lost;
        return;
    }

    const bool willEat = state_.food.has_value() && next == *state_.food;

    bool hitsBody = false;
    for (const Point& segment : state_.snake) {
        if (segment == next) {
            hitsBody = true;
            break;
        }
    }
    if (hitsBody) {
        // Entering the cell vacated by the tail is legal only when the snake
        // does not grow this tick.
        const bool hitsTail = (next == state_.snake.back());
        if (!(!willEat && hitsTail)) {
            state_.phase = Phase::Lost;
            return;
        }
    }

    state_.snake.push_front(next);

    if (willEat) {
        state_.score += cfg_.pointsPerFood;
        const std::size_t totalCells =
            static_cast<std::size_t>(std::max(0, cfg_.width)) *
            static_cast<std::size_t>(std::max(0, cfg_.height));
        if (state_.snake.size() == totalCells) {
            state_.food.reset();
            state_.phase = Phase::Won;
            return;
        }
        state_.food = spawnFood();
        if (!state_.food.has_value()) {
            state_.phase = Phase::Won;
            return;
        }
    } else {
        state_.snake.pop_back();
    }

    state_.phase = Phase::Running;
}

void Game::restart() {
    if (state_.phase != Phase::Lost && state_.phase != Phase::Won) {
        return;
    }
    resetToReady();
}
