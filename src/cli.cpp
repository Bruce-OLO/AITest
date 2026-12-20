#include "cli.hpp"

#include <limits>

namespace {

bool parseSeedValue(const std::string& text, std::uint64_t& out) {
    if (text.empty()) {
        return false;
    }
    const std::uint64_t max = std::numeric_limits<std::uint64_t>::max();
    std::uint64_t value = 0;
    for (char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
        const std::uint64_t digit = static_cast<std::uint64_t>(c - '0');
        if (value > (max - digit) / 10) {
            return false;
        }
        value = value * 10 + digit;
    }
    out = value;
    return true;
}

}  // namespace

CliOptions parseCli(int argc, char** argv) {
    CliOptions options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help") {
            options.help = true;
        } else if (arg == "--seed") {
            if (i + 1 >= argc) {
                options.error = "--seed requires a value";
                return options;
            }
            const std::string value = argv[++i];
            std::uint64_t parsed = 0;
            if (!parseSeedValue(value, parsed)) {
                options.error = "invalid --seed value '" + value +
                                "' (expected an unsigned decimal integer)";
                return options;
            }
            options.hasSeed = true;
            options.seed = parsed;
        } else {
            options.error = "unknown option or unexpected argument: '" + arg + "'";
            return options;
        }
    }
    return options;
}

std::string usageText() {
    return
        "Snake - terminal snake game in C++\n"
        "\n"
        "Usage: snake [--seed <unsigned-integer>] [--help]\n"
        "\n"
        "Options:\n"
        "  --seed <n>   Fix the random seed (decimal unsigned 64-bit integer)\n"
        "  --help       Show this help and exit\n"
        "\n"
        "Controls:\n"
        "  Enter/Space  Start the game\n"
        "  Arrows/WASD  Turn the snake\n"
        "  P            Pause / resume\n"
        "  R            Restart after game over or win\n"
        "  Q            Quit\n"
        "\n"
        "Board: 20 x 15 cells, tick: 150 ms, food: 10 points, initial length: 3.\n"
        "Requires a terminal of at least 80 x 24 characters.\n";
}
