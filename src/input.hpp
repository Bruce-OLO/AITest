#ifndef SNAKE_INPUT_HPP
#define SNAKE_INPUT_HPP

#include <chrono>
#include <vector>

enum class Key { Quit, Interrupt, Start, Pause, Restart, Up, Down, Left, Right };

// Converts raw terminal bytes into logical keys. Arrow escape sequences are
// parsed by a bounded state machine and dropped when left incomplete for
// longer than 100 ms.
class InputParser {
public:
    InputParser() = default;

    std::vector<Key> feed(unsigned char byte,
                          std::chrono::steady_clock::time_point now);
    std::vector<Key> expire(std::chrono::steady_clock::time_point now);

    void reset() noexcept;

private:
    enum class State { Normal, Esc, Csi, Ss3 };

    static constexpr std::chrono::milliseconds kSequenceTimeout{100};

    State state_ = State::Normal;
    std::chrono::steady_clock::time_point stateSince_{};
    bool csiHasParams_ = false;
};

#endif  // SNAKE_INPUT_HPP
