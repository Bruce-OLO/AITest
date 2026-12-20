#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include <sys/select.h>
#include <unistd.h>

#include "cli.hpp"
#include "game.hpp"
#include "input.hpp"
#include "render.hpp"
#include "scheduler.hpp"
#include "terminal.hpp"

namespace {

volatile std::sig_atomic_t g_terminationSignal = 0;
volatile std::sig_atomic_t g_winchPending = 0;

void handleTerminationSignal(int signo) {
    g_terminationSignal = signo;
}

void handleWinchSignal(int) {
    g_winchPending = 1;
}

bool installSignalHandlers() {
    struct sigaction termAction {};
    termAction.sa_handler = handleTerminationSignal;
    sigemptyset(&termAction.sa_mask);
    termAction.sa_flags = 0;  // No SA_RESTART: poll()/read() must be interrupted.
    if (::sigaction(SIGINT, &termAction, nullptr) != 0) {
        return false;
    }
    if (::sigaction(SIGTERM, &termAction, nullptr) != 0) {
        return false;
    }

    struct sigaction winchAction {};
    winchAction.sa_handler = handleWinchSignal;
    sigemptyset(&winchAction.sa_mask);
    winchAction.sa_flags = 0;
    if (::sigaction(SIGWINCH, &winchAction, nullptr) != 0) {
        return false;
    }
    return true;
}

std::uint64_t makeNonFixedSeed() {
    std::uint64_t seed = 0;
    try {
        std::random_device rd;
        seed = (static_cast<std::uint64_t>(rd()) << 32) ^
               static_cast<std::uint64_t>(rd());
    } catch (...) {
        seed = 0;
    }
    seed ^= static_cast<std::uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    seed ^= static_cast<std::uint64_t>(::getpid()) * 0x9E3779B97F4A7C15ULL;
    return seed;
}

int exitCodeForSignal(int signo) {
    if (signo == SIGINT) {
        return 130;
    }
    if (signo == SIGTERM) {
        return 143;
    }
    return 128 + signo;
}

void printUsageError(const std::string& message) {
    std::cerr << "snake: " << message << "\n\n" << usageText();
}

Direction directionForKey(Key key) {
    switch (key) {
        case Key::Up:
            return Direction::Up;
        case Key::Down:
            return Direction::Down;
        case Key::Left:
            return Direction::Left;
        case Key::Right:
            return Direction::Right;
        default:
            return Direction::Right;
    }
}

int runGameSession(const Config& cfg, std::uint64_t seed,
                   const terminal::Size& initialSize, TerminalGuard& guard) {
    Game game(seed, cfg);
    TickScheduler scheduler(std::chrono::milliseconds(cfg.tickMs));
    InputParser parser;

    terminal::Size size = initialSize;
    bool tooSmall = (size.cols < render::kMinCols || size.rows < render::kMinRows);
    bool dirty = true;

    // Block termination/resize signals outside pselect, so a signal that
    // arrives between the flag check and the wait cannot be lost: pselect
    // atomically unblocks them while waiting, delivering any pending signal.
    sigset_t blockedMask;
    sigemptyset(&blockedMask);
    sigaddset(&blockedMask, SIGINT);
    sigaddset(&blockedMask, SIGTERM);
    sigaddset(&blockedMask, SIGWINCH);
    sigset_t waitMask;
    if (::sigprocmask(SIG_BLOCK, &blockedMask, &waitMask) != 0) {
        guard.restore();
        std::cerr << "snake: failed to block signals: "
                  << std::strerror(errno) << "\n";
        return 1;
    }
    // Ensure pselect() unblocks the signals we handle even if the parent
    // process happened to have them blocked.
    sigdelset(&waitMask, SIGINT);
    sigdelset(&waitMask, SIGTERM);
    sigdelset(&waitMask, SIGWINCH);

    for (;;) {
        if (g_terminationSignal != 0) {
            const int signo = static_cast<int>(g_terminationSignal);
            guard.restore();
            return exitCodeForSignal(signo);
        }

        if (g_winchPending != 0) {
            g_winchPending = 0;
            terminal::Size newSize = size;
            if (terminal::getSize(STDOUT_FILENO, newSize)) {
                size = newSize;
            }
            const bool nowTooSmall =
                (size.cols < render::kMinCols || size.rows < render::kMinRows);
            if (nowTooSmall && !tooSmall) {
                tooSmall = true;
                scheduler.stop();
                game.clearPending();
            } else if (!nowTooSmall && tooSmall) {
                tooSmall = false;
                if (game.state().phase == Phase::Running) {
                    scheduler.reset(std::chrono::steady_clock::now());
                }
            }
            dirty = true;
        }

        if (dirty) {
            const std::string frame = render::renderFrame(game.state(), cfg, tooSmall);
            if (!terminal::writeAll(STDOUT_FILENO, frame)) {
                guard.restore();
                std::cerr << "snake: failed to write to terminal: "
                          << std::strerror(errno) << "\n";
                return 1;
            }
            dirty = false;
        }

        int timeoutMs = -1;
        if (!tooSmall && game.state().phase == Phase::Running) {
            const auto now = std::chrono::steady_clock::now();
            const auto remaining = scheduler.untilNext(now);
            if (remaining.has_value()) {
                const auto count = remaining->count();
                if (count <= 0) {
                    timeoutMs = 0;
                } else if (count > static_cast<long long>(std::numeric_limits<int>::max())) {
                    timeoutMs = std::numeric_limits<int>::max();
                } else {
                    timeoutMs = static_cast<int>(count);
                }
            }
        }

        fd_set readFds;
        FD_ZERO(&readFds);
        FD_SET(STDIN_FILENO, &readFds);
        const struct timespec* timeoutPtr = nullptr;
        struct timespec timeoutValue {};
        if (timeoutMs >= 0) {
            timeoutValue.tv_sec = timeoutMs / 1000;
            timeoutValue.tv_nsec = static_cast<long>(timeoutMs % 1000) * 1000000L;
            timeoutPtr = &timeoutValue;
        }
        const int selectResult =
            ::pselect(STDIN_FILENO + 1, &readFds, nullptr, nullptr, timeoutPtr,
                      &waitMask);
        if (selectResult < 0) {
            if (errno == EINTR) {
                continue;
            }
            guard.restore();
            std::cerr << "snake: pselect failed: " << std::strerror(errno) << "\n";
            return 1;
        }

        if (selectResult > 0 && FD_ISSET(STDIN_FILENO, &readFds)) {
            unsigned char buffer[64];
            const ssize_t bytesRead = ::read(STDIN_FILENO, buffer, sizeof(buffer));
            if (bytesRead > 0) {
                const auto inputNow = std::chrono::steady_clock::now();
                std::vector<Key> keys;
                for (ssize_t i = 0; i < bytesRead; ++i) {
                    std::vector<Key> produced = parser.feed(buffer[i], inputNow);
                    keys.insert(keys.end(), produced.begin(), produced.end());
                }
                for (Key key : keys) {
                    if (key == Key::Quit) {
                        guard.restore();
                        return 0;
                    }
                    if (key == Key::Interrupt) {
                        guard.restore();
                        return 130;
                    }
                    if (tooSmall) {
                        continue;
                    }
                    const Phase phase = game.state().phase;
                    switch (key) {
                        case Key::Start:
                            if (phase == Phase::Ready) {
                                game.start();
                                scheduler.reset(std::chrono::steady_clock::now());
                                dirty = true;
                            }
                            break;
                        case Key::Pause:
                            if (phase == Phase::Running || phase == Phase::Paused) {
                                game.togglePause();
                                if (game.state().phase == Phase::Running) {
                                    scheduler.reset(std::chrono::steady_clock::now());
                                } else {
                                    scheduler.stop();
                                }
                                dirty = true;
                            }
                            break;
                        case Key::Restart:
                            if (phase == Phase::Lost || phase == Phase::Won) {
                                game.restart();
                                scheduler.stop();
                                dirty = true;
                            }
                            break;
                        case Key::Up:
                        case Key::Down:
                        case Key::Left:
                        case Key::Right:
                            if (phase == Phase::Running) {
                                game.requestDirection(directionForKey(key));
                            }
                            break;
                        case Key::Quit:
                        case Key::Interrupt:
                            break;
                    }
                }
            } else if (bytesRead == 0) {
                guard.restore();
                std::cerr << "snake: input closed (EOF).\n";
                return 1;
            } else {
                if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
                    continue;
                }
                guard.restore();
                std::cerr << "snake: failed to read input: "
                          << std::strerror(errno) << "\n";
                return 1;
            }
        }

        if (!tooSmall && game.state().phase == Phase::Running) {
            const auto now = std::chrono::steady_clock::now();
            if (scheduler.due(now)) {
                game.tick();
                if (game.state().phase != Phase::Running) {
                    scheduler.stop();
                }
                dirty = true;
            }
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    const CliOptions options = parseCli(argc, argv);
    if (!options.error.empty()) {
        printUsageError(options.error);
        return 2;
    }
    if (options.help) {
        std::cout << usageText();
        return 0;
    }

    if (!terminal::isTty(STDIN_FILENO) || !terminal::isTty(STDOUT_FILENO)) {
        std::cerr << "snake: stdin and stdout must be attached to a terminal (TTY).\n";
        return 1;
    }

    terminal::Size size {};
    if (!terminal::getSize(STDOUT_FILENO, size)) {
        std::cerr << "snake: unable to determine terminal size (need at least 80x24).\n";
        return 1;
    }
    if (size.cols < render::kMinCols || size.rows < render::kMinRows) {
        std::cerr << "snake: terminal too small: " << size.cols << "x" << size.rows
                  << " (need at least " << render::kMinCols << "x"
                  << render::kMinRows << ").\n";
        return 1;
    }

    if (!installSignalHandlers()) {
        std::cerr << "snake: failed to install signal handlers: "
                  << std::strerror(errno) << "\n";
        return 1;
    }

    TerminalGuard guard;
    std::string terminalError;
    if (!guard.enter(terminalError)) {
        std::cerr << "snake: " << terminalError << "\n";
        return 1;
    }

    const Config cfg {};
    const std::uint64_t seed = options.hasSeed ? options.seed : makeNonFixedSeed();

    try {
        return runGameSession(cfg, seed, size, guard);
    } catch (const std::exception& exc) {
        guard.restore();
        std::cerr << "snake: unexpected error: " << exc.what() << "\n";
        return 1;
    } catch (...) {
        guard.restore();
        std::cerr << "snake: unexpected error.\n";
        return 1;
    }
}
