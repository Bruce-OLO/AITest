#include "input.hpp"

#include <optional>

namespace {

bool isQuit(unsigned char byte) {
    return byte == 'q' || byte == 'Q';
}

bool isInterrupt(unsigned char byte) {
    return byte == 0x03;
}

std::optional<Key> arrowKey(unsigned char finalByte) {
    switch (finalByte) {
        case 'A':
            return Key::Up;
        case 'B':
            return Key::Down;
        case 'C':
            return Key::Right;
        case 'D':
            return Key::Left;
        default:
            return std::nullopt;
    }
}

}  // namespace

void InputParser::reset() noexcept {
    state_ = State::Normal;
    stateSince_ = std::chrono::steady_clock::time_point{};
    csiHasParams_ = false;
}

std::vector<Key> InputParser::feed(unsigned char byte,
                                   std::chrono::steady_clock::time_point now) {
    std::vector<Key> keys;

    if (state_ != State::Normal && now - stateSince_ > kSequenceTimeout) {
        state_ = State::Normal;
        csiHasParams_ = false;
    }

    // At most two passes: the second pass reinterprets a byte after a lone ESC.
    for (int pass = 0; pass < 2; ++pass) {
        switch (state_) {
            case State::Normal:
                if (byte == 0x1B) {
                    state_ = State::Esc;
                    stateSince_ = now;
                    return keys;
                }
                if (isQuit(byte)) {
                    keys.push_back(Key::Quit);
                } else if (isInterrupt(byte)) {
                    keys.push_back(Key::Interrupt);
                } else if (byte == 'p' || byte == 'P') {
                    keys.push_back(Key::Pause);
                } else if (byte == 'r' || byte == 'R') {
                    keys.push_back(Key::Restart);
                } else if (byte == '\r' || byte == '\n' || byte == ' ') {
                    keys.push_back(Key::Start);
                } else if (byte == 'w' || byte == 'W') {
                    keys.push_back(Key::Up);
                } else if (byte == 's' || byte == 'S') {
                    keys.push_back(Key::Down);
                } else if (byte == 'a' || byte == 'A') {
                    keys.push_back(Key::Left);
                } else if (byte == 'd' || byte == 'D') {
                    keys.push_back(Key::Right);
                }
                return keys;

            case State::Esc:
                if (isQuit(byte)) {
                    state_ = State::Normal;
                    keys.push_back(Key::Quit);
                    return keys;
                }
                if (isInterrupt(byte)) {
                    state_ = State::Normal;
                    keys.push_back(Key::Interrupt);
                    return keys;
                }
                if (byte == '[') {
                    state_ = State::Csi;
                    csiHasParams_ = false;
                    stateSince_ = now;
                    return keys;
                }
                if (byte == 'O') {
                    state_ = State::Ss3;
                    csiHasParams_ = false;
                    stateSince_ = now;
                    return keys;
                }
                // Lone ESC: drop it and interpret the current byte normally.
                state_ = State::Normal;
                stateSince_ = now;
                continue;

            case State::Csi:
                if (isQuit(byte)) {
                    state_ = State::Normal;
                    csiHasParams_ = false;
                    keys.push_back(Key::Quit);
                    return keys;
                }
                if (isInterrupt(byte)) {
                    state_ = State::Normal;
                    csiHasParams_ = false;
                    keys.push_back(Key::Interrupt);
                    return keys;
                }
                if (byte >= 0x20 && byte <= 0x3F) {
                    // Parameter or intermediate byte (e.g. ESC [ 1 ; 5 A).
                    csiHasParams_ = true;
                    stateSince_ = now;
                    return keys;
                }
                if (byte >= 0x40 && byte <= 0x7E) {
                    if (!csiHasParams_) {
                        const auto key = arrowKey(byte);
                        if (key.has_value()) {
                            keys.push_back(*key);
                        }
                    }
                    state_ = State::Normal;
                    csiHasParams_ = false;
                    return keys;
                }
                state_ = State::Normal;
                csiHasParams_ = false;
                continue;

            case State::Ss3:
                if (isQuit(byte)) {
                    state_ = State::Normal;
                    keys.push_back(Key::Quit);
                    return keys;
                }
                if (isInterrupt(byte)) {
                    state_ = State::Normal;
                    keys.push_back(Key::Interrupt);
                    return keys;
                }
                if (byte >= 0x40 && byte <= 0x7E) {
                    const auto key = arrowKey(byte);
                    if (key.has_value()) {
                        keys.push_back(*key);
                    }
                    state_ = State::Normal;
                    return keys;
                }
                state_ = State::Normal;
                continue;
        }
    }
    return keys;
}

std::vector<Key> InputParser::expire(std::chrono::steady_clock::time_point now) {
    if (state_ != State::Normal && now - stateSince_ > kSequenceTimeout) {
        state_ = State::Normal;
        csiHasParams_ = false;
    }
    return {};
}
