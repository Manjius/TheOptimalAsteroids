#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "world/Particle.hpp"

namespace mobilegame {

enum class GroupKind : std::uint8_t {
    Ship,
    Asteroid,
    Bullet,
    Debris,
};

struct ParticleGroup {
    static constexpr std::uint8_t kNeedsSplitCheck = 1U << 0;

    ParticleGroup() = default;
    ParticleGroup(const ParticleGroup&) = delete;
    ParticleGroup& operator=(const ParticleGroup&) = delete;
    ParticleGroup(ParticleGroup&&) noexcept = default;
    ParticleGroup& operator=(ParticleGroup&&) noexcept = default;
    ~ParticleGroup() = default;

    GroupKind kind = GroupKind::Debris;

    // Group position and velocity live in screen-space pixels.
    // int16_t keeps the values signed and tiny while easily covering 0..255.
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t vx = 0;
    std::int16_t vy = 0;
    std::uint8_t flags = 0;

    std::vector<Particle> particles;

    bool needs_split_check() const {
        return (flags & kNeedsSplitCheck) != 0;
    }

    void mark_needs_split_check() {
        flags |= kNeedsSplitCheck;
    }

    void clear_split_check() {
        flags &= static_cast<std::uint8_t>(~kNeedsSplitCheck);
    }
};

}  // namespace mobilegame
