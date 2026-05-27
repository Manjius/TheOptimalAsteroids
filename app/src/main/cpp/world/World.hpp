#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "game/BitScreen.hpp"
#include "game/GameInput.hpp"
#include "world/ParticleGroup.hpp"

namespace mobilegame {

class World {
public:
    World();

    void update(float deltaSeconds, const GameInput& input);
    void draw_to(BitScreen& screen) const;

private:
    struct OccupancyCell {
        std::int16_t groupIndex = -1;
        std::uint16_t particleIndex = 0;
    };

    static ParticleGroup create_ship();
    static ParticleGroup create_bullet(
        const ParticleGroup& ship,
        std::int16_t vx,
        std::int16_t vy,
        std::int16_t xOffset);
    static ParticleGroup create_asteroid(
        std::int16_t x,
        std::int16_t y,
        std::int16_t vx,
        std::int16_t vy,
        std::int8_t radius,
        std::uint8_t seed);
    static bool should_collide(GroupKind first, GroupKind second);
    static int occupancy_index(int x, int y);

    ParticleGroup& ship();
    const ParticleGroup& ship() const;
    void keep_inside_screen(ParticleGroup& group) const;
    void wrap_asteroid(ParticleGroup& group) const;
    void clear_collision_map();
    void build_collision_map_and_mark_collisions();
    void compact_dead_particles();
    void split_dirty_asteroids();
    void remove_dead_groups();

    std::vector<ParticleGroup> groups_;
    std::array<OccupancyCell, BitScreen::kWidth * BitScreen::kHeight> occupancy_;
    std::uint8_t primaryFireCooldownTicks_ = 0;
    std::uint8_t scatterFireCooldownTicks_ = 0;
    std::uint8_t asteroidMoveTick_ = 0;
};

}  // namespace mobilegame
