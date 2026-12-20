#include "terminal.hpp"

#include <cerrno>
#include <cstring>
#include <sys/ioctl.h>
#include <unistd.h>

namespace terminal {

bool isTty(int fd) noexcept {
    return ::isatty(fd) == 1;
}

bool getSize(int fd, Size& out) noexcept {
    struct winsize ws {};
    if (::ioctl(fd, TIOCGWINSZ, &ws) != 0) {
        return false;
    }
    out.cols = static_cast<int>(ws.ws_col);
    out.rows = static_cast<int>(ws.ws_row);
    return true;
}

bool writeAll(int fd, const std::string& data) noexcept {
    const char* cursor = data.data();
    std::size_t remaining = data.size();
    while (remaining > 0) {
        const ssize_t written = ::write(fd, cursor, remaining);
        if (written < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (written == 0) {
            return false;
        }
        cursor += written;
        remaining -= static_cast<std::size_t>(written);
    }
    return true;
}

}  // namespace terminal

TerminalGuard::~TerminalGuard() {
    restore();
}

bool TerminalGuard::enter(std::string& error) {
    if (active_) {
        return true;
    }
    if (::tcgetattr(STDIN_FILENO, &original_) != 0) {
        error = std::string("tcgetattr failed: ") + std::strerror(errno);
        return false;
    }
    struct termios raw = original_;
    raw.c_lflag &= ~(static_cast<tcflag_t>(ICANON) |
                     static_cast<tcflag_t>(ECHO) |
                     static_cast<tcflag_t>(IEXTEN));
    // Disable software flow control so Ctrl+S (XOFF) cannot freeze terminal
    // output and block the event loop, including quitting with Q.
    raw.c_iflag &= ~(static_cast<tcflag_t>(IXON) |
                     static_cast<tcflag_t>(IXOFF) |
                     static_cast<tcflag_t>(IXANY));
    // ISIG is kept on purpose so Ctrl+C still raises SIGINT.
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    if (::tcsetattr(STDIN_FILENO, TCSANOW, &raw) != 0) {
        error = std::string("tcsetattr failed: ") + std::strerror(errno);
        return false;
    }
    active_ = true;
    if (!terminal::writeAll(STDOUT_FILENO,
                            "\x1b[?1049h\x1b[?25l\x1b[2J\x1b[H")) {
        error = std::string("failed to write terminal setup sequence: ") +
                std::strerror(errno);
        restore();
        return false;
    }
    return true;
}

void TerminalGuard::restore() noexcept {
    if (!active_) {
        return;
    }
    active_ = false;
    terminal::writeAll(STDOUT_FILENO, "\x1b[0m\x1b[?25h\x1b[?1049l");
    ::tcsetattr(STDIN_FILENO, TCSANOW, &original_);
}
