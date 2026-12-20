#ifndef SNAKE_CLI_HPP
#define SNAKE_CLI_HPP

#include <cstdint>
#include <string>

struct CliOptions {
    bool help = false;
    bool hasSeed = false;
    std::uint64_t seed = 0;
    std::string error;  // Non-empty when arguments are invalid.
};

// Parses command line arguments without touching the terminal.
CliOptions parseCli(int argc, char** argv);

std::string usageText();

#endif  // SNAKE_CLI_HPP
