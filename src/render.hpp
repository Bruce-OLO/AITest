#ifndef SNAKE_RENDER_HPP
#define SNAKE_RENDER_HPP

#include <string>
#include <vector>

#include "game.hpp"

// Pure rendering helpers: game state -> ASCII lines -> ANSI frame.
namespace render {

inline constexpr int kMinCols = 80;
inline constexpr int kMinRows = 24;
inline constexpr int kFrameLines = 24;

// Returns the logical frame as exactly 24 ASCII lines (fixed 80x24 layout).
std::vector<std::string> renderLines(const GameState& state, const Config& cfg);

// Returns a complete terminal frame. When tooSmall is true only the
// "terminal too small" message is emitted (after clearing the screen).
std::string renderFrame(const GameState& state, const Config& cfg, bool tooSmall);

const char* stateLabel(Phase phase) noexcept;

}  // namespace render

#endif  // SNAKE_RENDER_HPP
