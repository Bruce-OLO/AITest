#include "render.hpp"

#include <algorithm>
#include <cstddef>

namespace render {
namespace {

std::string repeat(char c, int count) {
    if (count <= 0) {
        return std::string();
    }
    return std::string(static_cast<std::size_t>(count), c);
}

const char* controlsFor(Phase phase) {
    switch (phase) {
        case Phase::Ready:
            return "Controls: Enter/Space start | Q quit";
        case Phase::Running:
            return "Controls: Arrows/WASD turn | P pause | Q quit";
        case Phase::Paused:
            return "Controls: P resume | Q quit";
        case Phase::Lost:
        case Phase::Won:
            return "Controls: R restart | Q quit";
    }
    return "";
}

std::string messageFor(const GameState& state) {
    switch (state.phase) {
        case Phase::Ready:
            return "Press Enter or Space to start.";
        case Phase::Running:
            return "";
        case Phase::Paused:
            return "*** PAUSED ***";
        case Phase::Lost:
            return "GAME OVER - Final score: " + std::to_string(state.score);
        case Phase::Won:
            return "YOU WIN - Final score: " + std::to_string(state.score);
    }
    return "";
}

}  // namespace

const char* stateLabel(Phase phase) noexcept {
    switch (phase) {
        case Phase::Ready:
            return "READY";
        case Phase::Running:
            return "RUNNING";
        case Phase::Paused:
            return "PAUSED";
        case Phase::Lost:
            return "LOST";
        case Phase::Won:
            return "WON";
    }
    return "UNKNOWN";
}

std::vector<std::string> renderLines(const GameState& state, const Config& cfg) {
    std::vector<std::string> lines;
    lines.reserve(kFrameLines);

    const int width = std::max(0, cfg.width);
    const int height = std::max(0, cfg.height);

    lines.push_back("Snake C++ | Score: " + std::to_string(state.score) +
                    " | State: " + stateLabel(state.phase) +
                    " | Length: " + std::to_string(state.snake.size()));
    lines.push_back("+" + repeat('-', width) + "+");

    const Point head = state.snake.empty() ? Point{-1, -1} : state.snake.front();
    for (int y = 0; y < height; ++y) {
        std::string row;
        row.reserve(static_cast<std::size_t>(width) + 2);
        row.push_back('|');
        for (int x = 0; x < width; ++x) {
            char cell = ' ';
            if (state.food.has_value() && state.food->x == x && state.food->y == y) {
                cell = '*';
            }
            if (head.x == x && head.y == y) {
                cell = '@';
            } else {
                for (std::size_t i = 1; i < state.snake.size(); ++i) {
                    if (state.snake[i].x == x && state.snake[i].y == y) {
                        cell = 'o';
                        break;
                    }
                }
            }
            row.push_back(cell);
        }
        row.push_back('|');
        lines.push_back(row);
    }

    lines.push_back("+" + repeat('-', width) + "+");
    lines.push_back("");
    lines.push_back(controlsFor(state.phase));
    lines.push_back("Legend: @ head  o body  * food");
    lines.push_back(messageFor(state));

    while (lines.size() < static_cast<std::size_t>(kFrameLines)) {
        lines.push_back("");
    }
    if (lines.size() > static_cast<std::size_t>(kFrameLines)) {
        lines.resize(static_cast<std::size_t>(kFrameLines));
    }
    return lines;
}

std::string renderFrame(const GameState& state, const Config& cfg, bool tooSmall) {
    if (tooSmall) {
        return "\x1b[2J\x1b[H"
               "Terminal too small. Need at least 80x24. Resize or press Q to quit."
               "\x1b[K";
    }

    const std::vector<std::string> lines = renderLines(state, cfg);
    std::string frame;
    frame.reserve(2048);
    frame += "\x1b[H";
    for (std::size_t i = 0; i < lines.size(); ++i) {
        frame += lines[i];
        frame += "\x1b[K";
        if (i + 1 < lines.size()) {
            frame += "\r\n";
        }
    }
    return frame;
}

}  // namespace render
