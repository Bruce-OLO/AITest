#include <chrono>
#include <cstdint>
#include <deque>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "game.hpp"
#include "input.hpp"
#include "render.hpp"
#include "rng.hpp"
#include "scheduler.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;
const char* g_currentTest = "";

void beginTest(const char* name) {
    g_currentTest = name;
}

#define CHECK(condition)                                                        \
    do {                                                                        \
        ++g_checks;                                                             \
        if (!(condition)) {                                                     \
            ++g_failures;                                                       \
            std::cout << "FAIL " << __FILE__ << ":" << __LINE__ << " ["         \
                      << g_currentTest << "] " << #condition << "\n";           \
        }                                                                       \
    } while (false)

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

Point pt(int x, int y) {
    return Point{x, y};
}

bool onSnake(const GameState& state, const Point& p) {
    for (const Point& segment : state.snake) {
        if (segment == p) {
            return true;
        }
    }
    return false;
}

GameState makeState(std::deque<Point> snake, Direction direction, Point food,
                    int score = 0, Phase phase = Phase::Running) {
    GameState state;
    state.snake = std::move(snake);
    state.direction = direction;
    state.food = food;
    state.score = score;
    state.phase = phase;
    return state;
}

GameState makeStateNoFood(std::deque<Point> snake, Direction direction,
                          int score = 0, Phase phase = Phase::Running) {
    GameState state;
    state.snake = std::move(snake);
    state.direction = direction;
    state.food = std::nullopt;
    state.score = score;
    state.phase = phase;
    return state;
}

std::string snapshot(const GameState& state) {
    std::string out = "phase=" + std::to_string(static_cast<int>(state.phase));
    out += ";score=" + std::to_string(state.score);
    out += ";len=" + std::to_string(state.snake.size());
    out += ";dir=" + std::to_string(static_cast<int>(state.direction));
    out += ";food=";
    if (state.food.has_value()) {
        out += std::to_string(state.food->x) + "," + std::to_string(state.food->y);
    } else {
        out += "none";
    }
    if (!state.snake.empty()) {
        out += ";head=" + std::to_string(state.snake[0].x) + "," +
               std::to_string(state.snake[0].y);
    }
    return out;
}

void test_configDefaults() {
    beginTest("configDefaults");
    Config cfg;
    CHECK(cfg.width == 20);
    CHECK(cfg.height == 15);
    CHECK(cfg.tickMs == 150);
    CHECK(cfg.initialLength == 3);
    CHECK(cfg.initialHeadX == 11);
    CHECK(cfg.initialHeadY == 7);
    CHECK(cfg.initialDirection == Direction::Right);
    CHECK(cfg.pointsPerFood == 10);
}

void testInitialState() {
    beginTest("initialState");
    Config cfg;
    Game game(1, cfg);
    const GameState& state = game.state();
    CHECK(state.phase == Phase::Ready);
    CHECK(state.snake.size() == 3);
    CHECK(state.snake[0] == pt(11, 7));
    CHECK(state.snake[1] == pt(10, 7));
    CHECK(state.snake[2] == pt(9, 7));
    CHECK(state.direction == Direction::Right);
    CHECK(!state.pendingDirection.has_value());
    CHECK(state.score == 0);
    CHECK(state.food.has_value());
    if (state.food.has_value()) {
        CHECK(state.food->x >= 0 && state.food->x < cfg.width);
        CHECK(state.food->y >= 0 && state.food->y < cfg.height);
        CHECK(!onSnake(state, *state.food));
    }

    // Ready does not move by itself, even if tick() is called.
    const auto before = state.snake;
    game.tick();
    CHECK(game.state().phase == Phase::Ready);
    CHECK(game.state().snake == before);
}

void testFoodSeedDeterminism() {
    beginTest("foodSeedDeterminism");
    Config cfg;
    Game a(1, cfg);
    Game b(1, cfg);
    CHECK(a.state().food.has_value());
    CHECK(b.state().food.has_value());
    CHECK(a.state().food == b.state().food);
    CHECK(a.state().snake == b.state().snake);
    CHECK(a.state().direction == b.state().direction);

    // Seed 0 is valid and does not change the initial snake.
    Game zero(0, cfg);
    CHECK(zero.state().snake == a.state().snake);
    CHECK(zero.state().direction == a.state().direction);
    CHECK(zero.state().food.has_value());
    CHECK(!onSnake(zero.state(), *zero.state().food));

    // Different seeds can produce different initial food positions.
    bool sawDifference = false;
    for (std::uint64_t seed = 0; seed < 10; ++seed) {
        Game game(seed, cfg);
        if (game.state().food != a.state().food) {
            sawDifference = true;
            break;
        }
    }
    CHECK(sawDifference);
}

void testTickMovement() {
    beginTest("tickMovement");
    GameState base = makeState({pt(5, 5), pt(4, 5), pt(3, 5)},
                               Direction::Right, pt(0, 0));
    Game game = Game::fromState(base, 123, Config{});
    game.tick();
    const GameState& state = game.state();
    CHECK(state.phase == Phase::Running);
    CHECK(state.snake.size() == 3);
    CHECK(state.snake[0] == pt(6, 5));
    CHECK(state.snake[1] == pt(5, 5));
    CHECK(state.snake[2] == pt(4, 5));
    CHECK(state.score == 0);
    CHECK(state.food == pt(0, 0));

    // Tick in non-Running phases is a no-op.
    GameState paused = base;
    paused.phase = Phase::Paused;
    Game pausedGame = Game::fromState(paused, 1, Config{});
    pausedGame.tick();
    CHECK(pausedGame.state().snake == base.snake);
    CHECK(pausedGame.state().phase == Phase::Paused);
}

void testWallCollision() {
    beginTest("wallCollision");
    struct Case {
        std::deque<Point> snake;
        Direction dir;
        Point food;
    };
    const std::vector<Case> cases = {
        {{pt(19, 5), pt(18, 5), pt(17, 5)}, Direction::Right, pt(0, 0)},
        {{pt(0, 5), pt(1, 5), pt(2, 5)}, Direction::Left, pt(19, 14)},
        {{pt(5, 0), pt(5, 1), pt(5, 2)}, Direction::Up, pt(0, 14)},
        {{pt(5, 14), pt(5, 13), pt(5, 12)}, Direction::Down, pt(0, 0)},
    };
    for (const Case& item : cases) {
        GameState base = makeState(item.snake, item.dir, item.food);
        Game game = Game::fromState(base, 7, Config{});
        game.tick();
        CHECK(game.state().phase == Phase::Lost);
        CHECK(game.state().snake == item.snake);
        CHECK(game.state().score == 0);
        game.tick();
        CHECK(game.state().snake == item.snake);
        CHECK(game.state().phase == Phase::Lost);
    }
}

void testSelfCollisionAndTailException() {
    beginTest("selfCollisionAndTailException");
    // Moving into a non-tail body segment loses.
    {
        GameState base = makeState(
            {pt(5, 5), pt(5, 6), pt(4, 6), pt(4, 5), pt(4, 4)},
            Direction::Down, pt(0, 0));
        Game game = Game::fromState(base, 9, Config{});
        game.tick();
        CHECK(game.state().phase == Phase::Lost);
        CHECK(game.state().snake.size() == 5);
        CHECK(game.state().snake[0] == pt(5, 5));
    }

    // Entering the cell vacated by the tail is allowed when not growing.
    {
        GameState base = makeState(
            {pt(5, 5), pt(6, 5), pt(6, 6), pt(5, 6)},
            Direction::Down, pt(0, 0));
        Game game = Game::fromState(base, 5, Config{});
        game.tick();
        CHECK(game.state().phase == Phase::Running);
        CHECK(game.state().snake.size() == 4);
        CHECK(game.state().snake[0] == pt(5, 6));
        CHECK(game.state().snake[1] == pt(5, 5));
        CHECK(game.state().snake[2] == pt(6, 5));
        CHECK(game.state().snake[3] == pt(6, 6));
        CHECK(game.state().score == 0);
    }

    // Growing into the current tail is a collision (food on tail).
    {
        GameState base = makeState(
            {pt(5, 5), pt(6, 5), pt(6, 6), pt(5, 6)},
            Direction::Down, pt(5, 6));
        Game game = Game::fromState(base, 5, Config{});
        game.tick();
        CHECK(game.state().phase == Phase::Lost);
        CHECK(game.state().snake.size() == 4);
        CHECK(game.state().snake[0] == pt(5, 5));
        CHECK(game.state().score == 0);
    }
}

void testFoodGrowthAndScore() {
    beginTest("foodGrowthAndScore");
    GameState base = makeState({pt(5, 5), pt(4, 5), pt(3, 5)},
                               Direction::Right, pt(6, 5));
    Game game = Game::fromState(base, 77, Config{});
    game.tick();
    const GameState& state = game.state();
    CHECK(state.phase == Phase::Running);
    CHECK(state.score == 10);
    CHECK(state.snake.size() == 4);
    CHECK(state.snake[0] == pt(6, 5));
    CHECK(state.snake[1] == pt(5, 5));
    CHECK(state.snake[2] == pt(4, 5));
    CHECK(state.snake[3] == pt(3, 5));  // Tail did not move.
    CHECK(state.food.has_value());
    if (state.food.has_value()) {
        CHECK(*state.food != pt(6, 5));
        CHECK(!onSnake(state, *state.food));
        CHECK(state.food->x >= 0 && state.food->x < 20);
        CHECK(state.food->y >= 0 && state.food->y < 15);
    }

    // A second food eaten adds another 10 points and one more segment.
    GameState second = state;
    second.food = pt(7, 5);
    Game game2 = Game::fromState(second, 78, Config{});
    game2.tick();
    CHECK(game2.state().score == 20);
    CHECK(game2.state().snake.size() == 5);
    CHECK(game2.state().snake[0] == pt(7, 5));
    CHECK(game2.state().snake[4] == pt(3, 5));
}

void testFullBoardWin() {
    beginTest("fullBoardWin");
    std::deque<Point> snake;
    snake.push_back(pt(18, 0));  // Head, food directly to its right.
    for (int y = 0; y < 15; ++y) {
        for (int x = 0; x < 20; ++x) {
            if ((x == 19 && y == 0) || (x == 18 && y == 0)) {
                continue;
            }
            snake.push_back(pt(x, y));
        }
    }
    CHECK(snake.size() == 299);
    GameState base = makeState(snake, Direction::Right, pt(19, 0));
    Game game = Game::fromState(base, 3, Config{});
    game.tick();
    CHECK(game.state().phase == Phase::Won);
    CHECK(game.state().snake.size() == 300);
    CHECK(!game.state().food.has_value());
    CHECK(game.state().score == 10);

    // Win stops movement and scoring.
    const auto snakeBefore = game.state().snake;
    game.tick();
    CHECK(game.state().phase == Phase::Won);
    CHECK(game.state().snake == snakeBefore);
    CHECK(game.state().score == 10);

    // Directions are ignored in Won.
    game.requestDirection(Direction::Down);
    CHECK(!game.state().pendingDirection.has_value());

    // Restart from Won resets the whole game to Ready.
    game.restart();
    const GameState& state = game.state();
    CHECK(state.phase == Phase::Ready);
    CHECK(state.snake.size() == 3);
    CHECK(state.snake[0] == pt(11, 7));
    CHECK(state.snake[1] == pt(10, 7));
    CHECK(state.snake[2] == pt(9, 7));
    CHECK(state.direction == Direction::Right);
    CHECK(state.score == 0);
    CHECK(!state.pendingDirection.has_value());
    CHECK(state.food.has_value());
    if (state.food.has_value()) {
        CHECK(!onSnake(state, *state.food));
    }
}

void testRestartClearsState() {
    beginTest("restartClearsState");
    GameState base = makeState({pt(19, 5), pt(18, 5), pt(17, 5)},
                               Direction::Right, pt(0, 0), 40);
    Game game = Game::fromState(base, 5, Config{});
    game.tick();
    CHECK(game.state().phase == Phase::Lost);
    CHECK(game.state().score == 40);
    game.restart();
    const GameState& state = game.state();
    CHECK(state.phase == Phase::Ready);
    CHECK(state.snake.size() == 3);
    CHECK(state.snake[0] == pt(11, 7));
    CHECK(state.direction == Direction::Right);
    CHECK(state.score == 0);
    CHECK(!state.pendingDirection.has_value());
    CHECK(state.food.has_value());
    if (state.food.has_value()) {
        CHECK(!onSnake(state, *state.food));
    }

    // Restart is ignored while Running or Ready.
    game.start();
    const auto runningSnake = game.state().snake;
    game.restart();
    CHECK(game.state().phase == Phase::Running);
    CHECK(game.state().snake == runningSnake);

    Game fresh(9, Config{});
    fresh.restart();
    CHECK(fresh.state().phase == Phase::Ready);
    CHECK(fresh.state().snake.size() == 3);
}

void testDirectionRules() {
    beginTest("directionRules");
    Config cfg;
    GameState base = makeState({pt(5, 5), pt(4, 5), pt(3, 5)},
                               Direction::Right, pt(19, 14));

    // Reverse input is ignored.
    {
        Game game = Game::fromState(base, 1, cfg);
        game.requestDirection(Direction::Left);
        CHECK(!game.state().pendingDirection.has_value());
        game.tick();
        CHECK(game.state().direction == Direction::Right);
        CHECK(game.state().snake[0] == pt(6, 5));
    }

    // Same direction is a no-op and does not consume the turn slot.
    {
        Game game = Game::fromState(base, 1, cfg);
        game.requestDirection(Direction::Right);
        CHECK(!game.state().pendingDirection.has_value());
        game.requestDirection(Direction::Up);
        CHECK(game.state().pendingDirection.has_value());
        if (game.state().pendingDirection.has_value()) {
            CHECK(*game.state().pendingDirection == Direction::Up);
        }
        // A second turn in the same interval is ignored.
        game.requestDirection(Direction::Left);
        CHECK(game.state().pendingDirection.has_value());
        if (game.state().pendingDirection.has_value()) {
            CHECK(*game.state().pendingDirection == Direction::Up);
        }
        game.tick();
        CHECK(game.state().direction == Direction::Up);
        CHECK(game.state().snake[0] == pt(5, 4));
        CHECK(!game.state().pendingDirection.has_value());
        // Only one turn applied; the next tick continues Up.
        game.tick();
        CHECK(game.state().direction == Direction::Up);
        CHECK(game.state().snake[0] == pt(5, 3));
    }

    // Two opposite rapid inputs never make the snake reverse in one tick.
    {
        Game game = Game::fromState(base, 1, cfg);
        game.requestDirection(Direction::Up);
        game.requestDirection(Direction::Down);
        game.tick();
        CHECK(game.state().direction == Direction::Up);
        CHECK(game.state().snake[0] == pt(5, 4));
    }

    // Directions are ignored in Ready, Paused and Lost/Won.
    {
        GameState ready = base;
        ready.phase = Phase::Ready;
        Game game = Game::fromState(ready, 1, cfg);
        game.requestDirection(Direction::Up);
        CHECK(!game.state().pendingDirection.has_value());
    }
    {
        GameState paused = base;
        paused.phase = Phase::Paused;
        Game game = Game::fromState(paused, 1, cfg);
        game.requestDirection(Direction::Up);
        CHECK(!game.state().pendingDirection.has_value());
    }
    {
        GameState lost = base;
        lost.phase = Phase::Lost;
        Game game = Game::fromState(lost, 1, cfg);
        game.requestDirection(Direction::Up);
        CHECK(!game.state().pendingDirection.has_value());
    }
    {
        GameState won = base;
        won.phase = Phase::Won;
        Game game = Game::fromState(won, 1, cfg);
        game.requestDirection(Direction::Up);
        CHECK(!game.state().pendingDirection.has_value());
    }
}

void testPauseClearsPending() {
    beginTest("pauseClearsPending");
    GameState base = makeState({pt(5, 5), pt(4, 5), pt(3, 5)},
                               Direction::Right, pt(19, 14));
    Game game = Game::fromState(base, 2, Config{});
    game.requestDirection(Direction::Up);
    game.togglePause();
    CHECK(game.state().phase == Phase::Paused);
    CHECK(!game.state().pendingDirection.has_value());
    game.requestDirection(Direction::Down);
    CHECK(!game.state().pendingDirection.has_value());
    game.togglePause();
    CHECK(game.state().phase == Phase::Running);
    CHECK(!game.state().pendingDirection.has_value());
    game.tick();
    CHECK(game.state().direction == Direction::Right);
    CHECK(game.state().snake[0] == pt(6, 5));

    // clearPending drops a queued turn without touching the phase.
    game.requestDirection(Direction::Up);
    CHECK(game.state().pendingDirection.has_value());
    game.clearPending();
    CHECK(!game.state().pendingDirection.has_value());
    CHECK(game.state().phase == Phase::Running);

    // start() only works from Ready; togglePause only Running<->Paused.
    Game fresh(3, Config{});
    fresh.togglePause();
    CHECK(fresh.state().phase == Phase::Ready);
    fresh.start();
    CHECK(fresh.state().phase == Phase::Running);
    fresh.start();
    CHECK(fresh.state().phase == Phase::Running);
    fresh.togglePause();
    CHECK(fresh.state().phase == Phase::Paused);
    fresh.togglePause();
    CHECK(fresh.state().phase == Phase::Running);
}

void testScheduler() {
    beginTest("scheduler");
    const Clock::time_point t0 = Clock::now();
    TickScheduler scheduler(milliseconds(150));
    CHECK(!scheduler.active());
    CHECK(!scheduler.due(t0));
    CHECK(!scheduler.untilNext(t0).has_value());

    scheduler.reset(t0);
    CHECK(scheduler.active());
    {
        const auto next = scheduler.untilNext(t0);
        CHECK(next.has_value());
        if (next.has_value()) {
            CHECK(next->count() == 150);
        }
    }
    CHECK(!scheduler.due(t0));
    CHECK(!scheduler.due(t0 + milliseconds(149)));
    CHECK(scheduler.due(t0 + milliseconds(150)));
    {
        const auto next = scheduler.untilNext(t0 + milliseconds(150));
        CHECK(next.has_value());
        if (next.has_value()) {
            CHECK(next->count() == 150);
        }
    }
    CHECK(!scheduler.due(t0 + milliseconds(150)));
    CHECK(!scheduler.due(t0 + milliseconds(299)));
    CHECK(scheduler.due(t0 + milliseconds(300)));

    // A long stall advances exactly one tick, never a burst.
    scheduler.reset(t0);
    CHECK(scheduler.due(t0 + milliseconds(1000)));
    CHECK(!scheduler.due(t0 + milliseconds(1000)));
    CHECK(!scheduler.due(t0 + milliseconds(1149)));
    CHECK(scheduler.due(t0 + milliseconds(1150)));

    scheduler.stop();
    CHECK(!scheduler.active());
    CHECK(!scheduler.due(t0 + milliseconds(5000)));
    CHECK(!scheduler.untilNext(t0 + milliseconds(5000)).has_value());

    scheduler.reset(t0 + milliseconds(5000));
    {
        const auto next = scheduler.untilNext(t0 + milliseconds(5000));
        CHECK(next.has_value());
        if (next.has_value()) {
            CHECK(next->count() == 150);
        }
    }
    {
        const auto partial = scheduler.untilNext(t0 + milliseconds(5040));
        CHECK(partial.has_value());
        if (partial.has_value()) {
            CHECK(partial->count() == 110);
        }
    }
    {
        const auto zero = scheduler.untilNext(t0 + milliseconds(5200));
        CHECK(zero.has_value());
        if (zero.has_value()) {
            CHECK(zero->count() == 0);
        }
    }
}

void testInputBasicMapping() {
    beginTest("inputBasicMapping");
    const Clock::time_point t0 = Clock::now();
    auto one = [&](unsigned char byte) {
        InputParser parser;
        return parser.feed(byte, t0);
    };
    auto checkKey = [&](unsigned char byte, Key expected) {
        const auto keys = one(byte);
        CHECK(keys.size() == 1);
        if (keys.size() == 1) {
            CHECK(keys[0] == expected);
        }
    };

    checkKey('q', Key::Quit);
    checkKey('Q', Key::Quit);
    checkKey('p', Key::Pause);
    checkKey('P', Key::Pause);
    checkKey('r', Key::Restart);
    checkKey('R', Key::Restart);
    checkKey('\r', Key::Start);
    checkKey('\n', Key::Start);
    checkKey(' ', Key::Start);
    checkKey('w', Key::Up);
    checkKey('W', Key::Up);
    checkKey('s', Key::Down);
    checkKey('S', Key::Down);
    checkKey('a', Key::Left);
    checkKey('A', Key::Left);
    checkKey('d', Key::Right);
    checkKey('D', Key::Right);
    checkKey(0x03, Key::Interrupt);

    CHECK(one('x').empty());
    CHECK(one('1').empty());
}

void testInputEscapeSequences() {
    beginTest("inputEscapeSequences");
    const Clock::time_point t0 = Clock::now();

    // CSI split across reads.
    {
        InputParser parser;
        CHECK(parser.feed(0x1B, t0).empty());
        CHECK(parser.feed('[', t0 + milliseconds(5)).empty());
        const auto keys = parser.feed('A', t0 + milliseconds(10));
        CHECK(keys.size() == 1);
        if (keys.size() == 1) {
            CHECK(keys[0] == Key::Up);
        }
    }
    // SS3 split across reads.
    {
        InputParser parser;
        CHECK(parser.feed(0x1B, t0).empty());
        CHECK(parser.feed('O', t0 + milliseconds(5)).empty());
        const auto keys = parser.feed('D', t0 + milliseconds(10));
        CHECK(keys.size() == 1);
        if (keys.size() == 1) {
            CHECK(keys[0] == Key::Left);
        }
    }
    // All arrow finals through both prefixes.
    const struct ArrowCase {
        char prefix;
        char finalByte;
        Key expected;
    } cases[] = {
        {'[', 'A', Key::Up},   {'[', 'B', Key::Down},
        {'[', 'C', Key::Right}, {'[', 'D', Key::Left},
        {'O', 'A', Key::Up},   {'O', 'B', Key::Down},
        {'O', 'C', Key::Right}, {'O', 'D', Key::Left},
    };
    for (const ArrowCase& item : cases) {
        InputParser parser;
        CHECK(parser.feed(0x1B, t0).empty());
        CHECK(parser.feed(static_cast<unsigned char>(item.prefix),
                          t0 + milliseconds(5)).empty());
        const auto keys = parser.feed(static_cast<unsigned char>(item.finalByte),
                                      t0 + milliseconds(10));
        CHECK(keys.size() == 1);
        if (keys.size() == 1) {
            CHECK(keys[0] == item.expected);
        }
    }
}

void testInputTimeoutAndUnknown() {
    beginTest("inputTimeoutAndUnknown");
    const Clock::time_point t0 = Clock::now();

    // Lone ESC expires after 100 ms.
    {
        InputParser parser;
        CHECK(parser.feed(0x1B, t0).empty());
        CHECK(parser.expire(t0 + milliseconds(50)).empty());
        CHECK(parser.expire(t0 + milliseconds(101)).empty());
        const auto keys = parser.feed('w', t0 + milliseconds(120));
        CHECK(keys.size() == 1);
        if (keys.size() == 1) {
            CHECK(keys[0] == Key::Up);
        }
    }
    // Lone ESC followed immediately by a normal key: ESC dropped, key parsed.
    {
        InputParser parser;
        CHECK(parser.feed(0x1B, t0).empty());
        const auto keys = parser.feed('d', t0 + milliseconds(10));
        CHECK(keys.size() == 1);
        if (keys.size() == 1) {
            CHECK(keys[0] == Key::Right);
        }
    }
    // Modified arrow (CSI with parameters) is consumed and ignored.
    {
        InputParser parser;
        CHECK(parser.feed(0x1B, t0).empty());
        CHECK(parser.feed('[', t0 + milliseconds(5)).empty());
        CHECK(parser.feed('1', t0 + milliseconds(10)).empty());
        CHECK(parser.feed(';', t0 + milliseconds(11)).empty());
        CHECK(parser.feed('5', t0 + milliseconds(12)).empty());
        CHECK(parser.feed('A', t0 + milliseconds(13)).empty());
        const auto keys = parser.feed('w', t0 + milliseconds(20));
        CHECK(keys.size() == 1);
        if (keys.size() == 1) {
            CHECK(keys[0] == Key::Up);
        }
    }
    // Unknown CSI final is consumed.
    {
        InputParser parser;
        CHECK(parser.feed(0x1B, t0).empty());
        CHECK(parser.feed('[', t0 + milliseconds(5)).empty());
        CHECK(parser.feed('Z', t0 + milliseconds(10)).empty());
        const auto keys = parser.feed('w', t0 + milliseconds(15));
        CHECK(keys.size() == 1);
        if (keys.size() == 1) {
            CHECK(keys[0] == Key::Up);
        }
    }
    // Sequence prefix that stalls past 100 ms is dropped.
    {
        InputParser parser;
        CHECK(parser.feed(0x1B, t0).empty());
        CHECK(parser.feed('[', t0 + milliseconds(10)).empty());
        CHECK(parser.expire(t0 + milliseconds(120)).empty());
        const auto keys = parser.feed('w', t0 + milliseconds(130));
        CHECK(keys.size() == 1);
        if (keys.size() == 1) {
            CHECK(keys[0] == Key::Up);
        }
    }
    // reset() clears pending escape state.
    {
        InputParser parser;
        CHECK(parser.feed(0x1B, t0).empty());
        parser.reset();
        const auto keys = parser.feed('s', t0 + milliseconds(5));
        CHECK(keys.size() == 1);
        if (keys.size() == 1) {
            CHECK(keys[0] == Key::Down);
        }
    }
}

void testInputQuitPriority() {
    beginTest("inputQuitPriority");
    const Clock::time_point t0 = Clock::now();

    {
        InputParser parser;
        CHECK(parser.feed(0x1B, t0).empty());
        const auto keys = parser.feed('q', t0 + milliseconds(10));
        CHECK(keys.size() == 1);
        if (keys.size() == 1) {
            CHECK(keys[0] == Key::Quit);
        }
    }
    {
        InputParser parser;
        CHECK(parser.feed(0x1B, t0).empty());
        CHECK(parser.feed('[', t0 + milliseconds(5)).empty());
        const auto keys = parser.feed('Q', t0 + milliseconds(10));
        CHECK(keys.size() == 1);
        if (keys.size() == 1) {
            CHECK(keys[0] == Key::Quit);
        }
        // Parser returned to Normal after the quit key.
        CHECK(parser.feed(0x1B, t0 + milliseconds(20)).empty());
        CHECK(parser.feed('[', t0 + milliseconds(25)).empty());
        const auto arrows = parser.feed('C', t0 + milliseconds(30));
        CHECK(arrows.size() == 1);
        if (arrows.size() == 1) {
            CHECK(arrows[0] == Key::Right);
        }
    }
    {
        InputParser parser;
        CHECK(parser.feed(0x1B, t0).empty());
        const auto keys = parser.feed(0x03, t0 + milliseconds(5));
        CHECK(keys.size() == 1);
        if (keys.size() == 1) {
            CHECK(keys[0] == Key::Interrupt);
        }
    }
    {
        InputParser parser;
        CHECK(parser.feed(0x1B, t0).empty());
        CHECK(parser.feed('[', t0 + milliseconds(5)).empty());
        const auto keys = parser.feed(0x03, t0 + milliseconds(10));
        CHECK(keys.size() == 1);
        if (keys.size() == 1) {
            CHECK(keys[0] == Key::Interrupt);
        }
    }
    {
        InputParser parser;
        const auto keys = parser.feed(0x03, t0);
        CHECK(keys.size() == 1);
        if (keys.size() == 1) {
            CHECK(keys[0] == Key::Interrupt);
        }
    }
}

void testRng() {
    beginTest("rng");
    Rng a(42);
    Rng b(42);
    bool sameSequence = true;
    for (int i = 0; i < 16; ++i) {
        if (a.next() != b.next()) {
            sameSequence = false;
        }
    }
    CHECK(sameSequence);

    Rng c(43);
    Rng d(42);
    bool differs = false;
    for (int i = 0; i < 16; ++i) {
        if (c.next() != d.next()) {
            differs = true;
        }
    }
    CHECK(differs);

    Rng uniform(0);
    for (int i = 0; i < 2000; ++i) {
        const std::size_t value = uniform.uniformIndex(300);
        CHECK(value < 300);
    }
    CHECK(uniform.uniformIndex(1) == 0);

    bool threw = false;
    try {
        (void)uniform.uniformIndex(0);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);
}

void testReproducibility() {
    beginTest("reproducibility");
    auto run = [](std::uint64_t seed) {
        std::vector<std::string> trace;
        Game game(seed, Config{});
        trace.push_back(snapshot(game.state()));
        game.start();
        for (int i = 0; i < 14; ++i) {
            if (i == 2) {
                game.requestDirection(Direction::Up);
            } else if (i == 5) {
                game.requestDirection(Direction::Right);
            }
            game.tick();
            trace.push_back(snapshot(game.state()));
        }
        return trace;
    };
    CHECK(run(12345) == run(12345));
    CHECK(run(0) == run(0));
}

void testRenderLayout() {
    beginTest("renderLayout");
    Config cfg;
    GameState state = makeState({pt(11, 7), pt(10, 7), pt(9, 7)},
                                Direction::Right, pt(3, 2), 0, Phase::Ready);
    const std::vector<std::string> lines = render::renderLines(state, cfg);
    CHECK(lines.size() == 24);
    for (const std::string& line : lines) {
        CHECK(line.size() <= 80);
        bool allAscii = true;
        for (unsigned char c : line) {
            if (c >= 128 || c < 32) {
                allAscii = false;
            }
        }
        CHECK(allAscii);
    }
    CHECK(lines[0].find("Snake C++") != std::string::npos);
    CHECK(lines[0].find("Score: 0") != std::string::npos);
    CHECK(lines[0].find("State: READY") != std::string::npos);
    CHECK(lines[0].find("Length: 3") != std::string::npos);
    CHECK(lines[1] == "+--------------------+");
    CHECK(lines[17] == "+--------------------+");
    CHECK(lines[18].empty());
    CHECK(lines[19] == "Controls: Enter/Space start | Q quit");
    CHECK(lines[20] == "Legend: @ head  o body  * food");
    CHECK(lines[21] == "Press Enter or Space to start.");
    CHECK(lines[22].empty());
    CHECK(lines[23].empty());

    int heads = 0;
    int bodies = 0;
    int foods = 0;
    for (int i = 2; i <= 16; ++i) {
        CHECK(lines[static_cast<std::size_t>(i)].size() == 22);
        CHECK(lines[static_cast<std::size_t>(i)].front() == '|');
        CHECK(lines[static_cast<std::size_t>(i)].back() == '|');
        for (char c : lines[static_cast<std::size_t>(i)]) {
            if (c == '@') {
                ++heads;
            } else if (c == 'o') {
                ++bodies;
            } else if (c == '*') {
                ++foods;
            }
        }
    }
    CHECK(heads == 1);
    CHECK(bodies == 2);
    CHECK(foods == 1);
    // Board row y=7 is lines[2+7], column x is at string index 1+x.
    CHECK(lines[9][1 + 11] == '@');
    CHECK(lines[9][1 + 10] == 'o');
    CHECK(lines[9][1 + 9] == 'o');
    CHECK(lines[2 + 2][1 + 3] == '*');
}

void testRenderStates() {
    beginTest("renderStates");
    Config cfg;
    const std::deque<Point> snake = {pt(5, 5), pt(4, 5), pt(3, 5)};

    GameState running = makeState(snake, Direction::Right, pt(10, 10), 30,
                                  Phase::Running);
    auto lines = render::renderLines(running, cfg);
    CHECK(lines[0].find("State: RUNNING") != std::string::npos);
    CHECK(lines[0].find("Score: 30") != std::string::npos);
    CHECK(lines[19] == "Controls: Arrows/WASD turn | P pause | Q quit");
    CHECK(lines[21].empty());

    GameState paused = running;
    paused.phase = Phase::Paused;
    lines = render::renderLines(paused, cfg);
    CHECK(lines[0].find("State: PAUSED") != std::string::npos);
    CHECK(lines[19] == "Controls: P resume | Q quit");
    CHECK(lines[21] == "*** PAUSED ***");

    GameState lost = running;
    lost.phase = Phase::Lost;
    lines = render::renderLines(lost, cfg);
    CHECK(lines[0].find("State: LOST") != std::string::npos);
    CHECK(lines[19] == "Controls: R restart | Q quit");
    CHECK(lines[21] == "GAME OVER - Final score: 30");

    GameState won = running;
    won.phase = Phase::Won;
    won.score = 2970;
    lines = render::renderLines(won, cfg);
    CHECK(lines[0].find("State: WON") != std::string::npos);
    CHECK(lines[0].find("Score: 2970") != std::string::npos);
    CHECK(lines[19] == "Controls: R restart | Q quit");
    CHECK(lines[21] == "YOU WIN - Final score: 2970");

    for (const std::string& line : lines) {
        CHECK(line.size() <= 80);
    }
}

void testRenderFrames() {
    beginTest("renderFrames");
    GameState state = makeState({pt(5, 5), pt(4, 5)}, Direction::Right,
                                pt(1, 1), 0, Phase::Running);
    const std::string frame = render::renderFrame(state, Config{}, false);
    CHECK(frame.rfind("\x1b[H", 0) == 0);
    CHECK(frame.find("State: RUNNING") != std::string::npos);
    CHECK(frame.find('@') != std::string::npos);
    CHECK(frame.find('*') != std::string::npos);

    std::size_t eraseCount = 0;
    std::size_t pos = 0;
    while ((pos = frame.find("\x1b[K", pos)) != std::string::npos) {
        ++eraseCount;
        pos += 3;
    }
    CHECK(eraseCount == 24);

    const std::string tooSmallFrame = render::renderFrame(state, Config{}, true);
    CHECK(tooSmallFrame.find("Terminal too small. Need at least 80x24. Resize or press Q to quit.") !=
          std::string::npos);
    CHECK(tooSmallFrame.find("\x1b[2J") != std::string::npos);
    CHECK(tooSmallFrame.find("Snake C++") == std::string::npos);
}

void testNoFoodState() {
    beginTest("noFoodState");
    // Defensive path: a game with no food still moves and never scores.
    GameState base = makeStateNoFood({pt(5, 5), pt(4, 5)}, Direction::Right);
    Game game = Game::fromState(base, 1, Config{});
    game.tick();
    CHECK(game.state().phase == Phase::Running);
    CHECK(game.state().snake.size() == 2);
    CHECK(game.state().snake[0] == pt(6, 5));
    CHECK(!game.state().food.has_value());
    CHECK(game.state().score == 0);
}

struct TestCase {
    const char* name;
    void (*fn)();
};

}  // namespace

int main() {
    const TestCase tests[] = {
        {"configDefaults", test_configDefaults},
        {"initialState", testInitialState},
        {"foodSeedDeterminism", testFoodSeedDeterminism},
        {"tickMovement", testTickMovement},
        {"wallCollision", testWallCollision},
        {"selfCollisionAndTailException", testSelfCollisionAndTailException},
        {"foodGrowthAndScore", testFoodGrowthAndScore},
        {"fullBoardWin", testFullBoardWin},
        {"restartClearsState", testRestartClearsState},
        {"directionRules", testDirectionRules},
        {"pauseClearsPending", testPauseClearsPending},
        {"scheduler", testScheduler},
        {"inputBasicMapping", testInputBasicMapping},
        {"inputEscapeSequences", testInputEscapeSequences},
        {"inputTimeoutAndUnknown", testInputTimeoutAndUnknown},
        {"inputQuitPriority", testInputQuitPriority},
        {"rng", testRng},
        {"reproducibility", testReproducibility},
        {"renderLayout", testRenderLayout},
        {"renderStates", testRenderStates},
        {"renderFrames", testRenderFrames},
        {"noFoodState", testNoFoodState},
    };

    int executed = 0;
    for (const TestCase& test : tests) {
        try {
            test.fn();
            ++executed;
        } catch (const std::exception& exc) {
            ++g_failures;
            std::cout << "ERROR [" << test.name << "] " << exc.what() << "\n";
        } catch (...) {
            ++g_failures;
            std::cout << "ERROR [" << test.name << "] unknown exception\n";
        }
    }

    if (g_failures != 0) {
        std::cout << "snake_tests: " << g_failures << " failure(s) across "
                  << g_checks << " checks in " << executed << "/"
                  << (sizeof(tests) / sizeof(tests[0])) << " tests\n";
        return 1;
    }
    std::cout << "snake_tests: all " << g_checks << " checks passed in "
              << executed << " tests\n";
    return 0;
}
