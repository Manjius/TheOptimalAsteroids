#pragma once

#include <cstdint>

namespace mobilegame {

struct Particle {
    static constexpr std::uint8_t kAlive = 1U << 0;

    // Local position inside its group.
    // Final screen position is group position + local position.
    // int8_t is enough because a centered 256-pixel object fits from -128..127.
    std::int8_t x = 0;
    std::int8_t y = 0;
    std::uint8_t flags = kAlive;

    bool is_alive() const {
        return (flags & kAlive) != 0;
    }

    void mark_dead() {
        flags &= static_cast<std::uint8_t>(~kAlive);
    }
};

}  // namespace mobilegame
