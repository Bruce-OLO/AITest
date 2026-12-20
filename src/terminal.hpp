#ifndef SNAKE_TERMINAL_HPP
#define SNAKE_TERMINAL_HPP

#include <string>
#include <termios.h>

namespace terminal {

struct Size {
    int cols = 0;
    int rows = 0;
};

bool isTty(int fd) noexcept;
bool getSize(int fd, Size& out) noexcept;
bool writeAll(int fd, const std::string& data) noexcept;

}  // namespace terminal

// RAII terminal lifecycle: saves termios, switches to raw-ish input mode,
// enters the alternate screen and restores everything exactly once.
class TerminalGuard {
public:
    TerminalGuard() = default;
    ~TerminalGuard();

    TerminalGuard(const TerminalGuard&) = delete;
    TerminalGuard& operator=(const TerminalGuard&) = delete;

    // Returns false and fills error without changing the terminal on failure.
    bool enter(std::string& error);

    void restore() noexcept;
    bool isActive() const noexcept { return active_; }

private:
    struct termios original_{};
    bool active_ = false;
};

#endif  // SNAKE_TERMINAL_HPP
