#include "world/World.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <future>
#include <utility>

namespace mobilegame {
namespace {

constexpr std::int16_t kShipStartX = BitScreen::kWidth / 2;
constexpr std::int16_t kShipStartY = BitScreen::kHeight / 2;
constexpr std::int16_t kAccelerationPerTick = 1;
constexpr std::int16_t kMaxVelocity = 1;
constexpr std::int16_t kBulletVelocityY = -1;
constexpr std::int16_t kShipTipOffsetY = -7;
constexpr std::uint8_t kAsteroidMovePeriod = 4;
constexpr std::uint8_t kFireCooldownTicks = 8;
constexpr std::uint8_t kScatterFireCooldownTicks = 12;
constexpr std::size_t kMinimumAsteroidChunkParticles = 5;
constexpr std::size_t kMaxConcurrentSplitJobs = 4;

struct AsteroidSplitResult {
    std::size_t groupIndex = 0;
    bool changed = false;
    std::vector<ParticleGroup> replacementGroups;
};

int wrap_screen_coordinate(int value) {
    value %= BitScreen::kWidth;
    if (value < 0) {
        value += BitScreen::kWidth;
    }
    return value;
}

std::int16_t velocity_step_away_from_center(int value, std::int16_t fallback) {
    if (value < 0) {
        return -1;
    }
    if (value > 0) {
        return 1;
    }
    return fallback;
}

// This function builds a replacement plan for one asteroid.
// It does not edit World::groups_, which is what makes it safe to run on a worker thread.
AsteroidSplitResult split_asteroid_group(
    std::size_t groupIndex,
    const ParticleGroup& asteroid) {
    AsteroidSplitResult result;
    result.groupIndex = groupIndex;

    if (asteroid.particles.size() < kMinimumAsteroidChunkParticles) {
        result.changed = true;
        return result;
    }

    int minX = asteroid.particles.front().x;
    int maxX = asteroid.particles.front().x;
    int minY = asteroid.particles.front().y;
    int maxY = asteroid.particles.front().y;

    for (const auto& particle : asteroid.particles) {
        minX = std::min(minX, static_cast<int>(particle.x));
        maxX = std::max(maxX, static_cast<int>(particle.x));
        minY = std::min(minY, static_cast<int>(particle.y));
        maxY = std::max(maxY, static_cast<int>(particle.y));
    }

    const int width = maxX - minX + 1;
    const int height = maxY - minY + 1;
    std::vector<std::int32_t> localLookup(
        static_cast<std::size_t>(width * height),
        -1);

    for (std::size_t particleIndex = 0; particleIndex < asteroid.particles.size();
         ++particleIndex) {
        const auto& particle = asteroid.particles[particleIndex];
        const int lookupX = particle.x - minX;
        const int lookupY = particle.y - minY;
        localLookup[static_cast<std::size_t>(lookupY * width + lookupX)] =
            static_cast<std::int32_t>(particleIndex);
    }

    std::vector<std::uint8_t> visited(asteroid.particles.size(), 0);
    std::vector<std::vector<std::size_t>> chunks;
    std::vector<std::size_t> stack;

    for (std::size_t startIndex = 0; startIndex < asteroid.particles.size(); ++startIndex) {
        if (visited[startIndex] != 0) {
            continue;
        }

        chunks.push_back({});
        auto& chunk = chunks.back();
        stack.clear();
        stack.push_back(startIndex);
        visited[startIndex] = 1;

        while (!stack.empty()) {
            const auto currentIndex = stack.back();
            stack.pop_back();
            chunk.push_back(currentIndex);

            const auto& currentParticle = asteroid.particles[currentIndex];
            for (int offsetY = -1; offsetY <= 1; ++offsetY) {
                for (int offsetX = -1; offsetX <= 1; ++offsetX) {
                    if (offsetX == 0 && offsetY == 0) {
                        continue;
                    }

                    const int neighborX = currentParticle.x + offsetX - minX;
                    const int neighborY = currentParticle.y + offsetY - minY;
                    if (neighborX < 0 ||
                        neighborX >= width ||
                        neighborY < 0 ||
                        neighborY >= height) {
                        continue;
                    }

                    const auto neighborIndex =
                        localLookup[static_cast<std::size_t>(neighborY * width + neighborX)];
                    if (neighborIndex < 0 ||
                        visited[static_cast<std::size_t>(neighborIndex)] != 0) {
                        continue;
                    }

                    visited[static_cast<std::size_t>(neighborIndex)] = 1;
                    stack.push_back(static_cast<std::size_t>(neighborIndex));
                }
            }
        }
    }

    if (chunks.size() <= 1) {
        return result;
    }

    result.changed = true;
    for (const auto& chunk : chunks) {
        if (chunk.size() < kMinimumAsteroidChunkParticles) {
            continue;
        }

        int chunkMinX = asteroid.particles[chunk.front()].x;
        int chunkMaxX = asteroid.particles[chunk.front()].x;
        int chunkMinY = asteroid.particles[chunk.front()].y;
        int chunkMaxY = asteroid.particles[chunk.front()].y;

        for (const auto particleIndex : chunk) {
            const auto& particle = asteroid.particles[particleIndex];
            chunkMinX = std::min(chunkMinX, static_cast<int>(particle.x));
            chunkMaxX = std::max(chunkMaxX, static_cast<int>(particle.x));
            chunkMinY = std::min(chunkMinY, static_cast<int>(particle.y));
            chunkMaxY = std::max(chunkMaxY, static_cast<int>(particle.y));
        }

        const int centerX = (chunkMinX + chunkMaxX) / 2;
        const int centerY = (chunkMinY + chunkMaxY) / 2;

        ParticleGroup newGroup;
        newGroup.kind = GroupKind::Asteroid;
        newGroup.x = static_cast<std::int16_t>(wrap_screen_coordinate(asteroid.x + centerX));
        newGroup.y = static_cast<std::int16_t>(wrap_screen_coordinate(asteroid.y + centerY));
        newGroup.vx = velocity_step_away_from_center(centerX, asteroid.vx);
        newGroup.vy = velocity_step_away_from_center(centerY, asteroid.vy);
        newGroup.particles.reserve(chunk.size());

        for (const auto particleIndex : chunk) {
            const auto& particle = asteroid.particles[particleIndex];
            newGroup.particles.push_back(Particle{
                .x = static_cast<std::int8_t>(particle.x - centerX),
                .y = static_cast<std::int8_t>(particle.y - centerY),
            });
        }

        result.replacementGroups.push_back(std::move(newGroup));
    }

    return result;
}

}  // namespace

World::World() {
    groups_.push_back(create_ship());
    groups_.push_back(create_asteroid(42, 42, 1, 0, 7, 1));
    groups_.push_back(create_asteroid(205, 48, -1, 1, 10, 2));
    groups_.push_back(create_asteroid(56, 205, 1, -1, 13, 3));
    groups_.push_back(create_asteroid(205, 190, -1, -1, 16, 4));
}

void World::update(float deltaSeconds, const GameInput& input) {
    // Movement is intentionally integer-based: velocity is pixels per update.
    // The delta is kept in the signature because Game already passes frame data,
    // but this first low-level version does not use fractional pixels.
    (void)deltaSeconds;

    auto& shipGroup = ship();

    if (input.thrustLeft) {
        shipGroup.vx -= kAccelerationPerTick;
    }
    if (input.thrustRight) {
        shipGroup.vx += kAccelerationPerTick;
    }
    if (input.thrustUp) {
        shipGroup.vy -= kAccelerationPerTick;
    }
    if (input.thrustDown) {
        shipGroup.vy += kAccelerationPerTick;
    }

    shipGroup.vx = std::clamp<std::int16_t>(shipGroup.vx, -kMaxVelocity, kMaxVelocity);
    shipGroup.vy = std::clamp<std::int16_t>(shipGroup.vy, -kMaxVelocity, kMaxVelocity);

    // Integer drag: if no thrust is being applied on an axis, move that velocity
    // one step back toward zero.
    if (!input.thrustLeft && !input.thrustRight) {
        if (shipGroup.vx > 0) {
            --shipGroup.vx;
        } else if (shipGroup.vx < 0) {
            ++shipGroup.vx;
        }
    }

    if (!input.thrustUp && !input.thrustDown) {
        if (shipGroup.vy > 0) {
            --shipGroup.vy;
        } else if (shipGroup.vy < 0) {
            ++shipGroup.vy;
        }
    }

    shipGroup.x += shipGroup.vx;
    shipGroup.y += shipGroup.vy;

    keep_inside_screen(shipGroup);

    if (primaryFireCooldownTicks_ > 0) {
        --primaryFireCooldownTicks_;
    }

    if (scatterFireCooldownTicks_ > 0) {
        --scatterFireCooldownTicks_;
    }

    if (input.firePrimary && primaryFireCooldownTicks_ == 0) {
        groups_.push_back(create_bullet(ship(), 0, kBulletVelocityY, 0));
        primaryFireCooldownTicks_ = kFireCooldownTicks;
    }

    if (input.fireScatter && scatterFireCooldownTicks_ == 0) {
        groups_.push_back(create_bullet(ship(), -1, kBulletVelocityY, -3));
        groups_.push_back(create_bullet(ship(), 0, kBulletVelocityY, 0));
        groups_.push_back(create_bullet(ship(), 1, kBulletVelocityY, 3));
        scatterFireCooldownTicks_ = kScatterFireCooldownTicks;
    }

    const bool moveAsteroids = asteroidMoveTick_ == 0;
    asteroidMoveTick_ = static_cast<std::uint8_t>((asteroidMoveTick_ + 1) % kAsteroidMovePeriod);

    for (auto& group : groups_) {
        if (group.kind == GroupKind::Bullet) {
            group.x += group.vx;
            group.y += group.vy;
        } else if (group.kind == GroupKind::Asteroid && moveAsteroids) {
            group.x += group.vx;
            group.y += group.vy;
            wrap_asteroid(group);
        }
    }

    clear_collision_map();
    build_collision_map_and_mark_collisions();
    compact_dead_particles();
    split_dirty_asteroids();
    remove_dead_groups();
}

void World::draw_to(BitScreen& screen) const {
    for (const auto& group : groups_) {
        for (const auto& particle : group.particles) {
            if (!particle.is_alive()) {
                continue;
            }

            if (group.kind == GroupKind::Asteroid) {
                screen.set_pixel(
                    wrap_screen_coordinate(group.x + particle.x),
                    wrap_screen_coordinate(group.y + particle.y),
                    true);
            } else {
                screen.set_pixel(group.x + particle.x, group.y + particle.y, true);
            }
        }
    }
}

ParticleGroup World::create_ship() {
    ParticleGroup group;
    group.kind = GroupKind::Ship;
    group.x = kShipStartX;
    group.y = kShipStartY;

    // A small filled triangle, pointing upward.
    // Particles are local to the group center.
    for (int y = -7; y <= 7; ++y) {
        const int halfWidth = (y + 7) / 2;
        for (int x = -halfWidth; x <= halfWidth; ++x) {
            group.particles.push_back(Particle{
                .x = static_cast<std::int8_t>(x),
                .y = static_cast<std::int8_t>(y),
            });
        }
    }

    return group;
}

ParticleGroup World::create_asteroid(
    std::int16_t x,
    std::int16_t y,
    std::int16_t vx,
    std::int16_t vy,
    std::int8_t radius,
    std::uint8_t seed) {
    ParticleGroup group;
    group.kind = GroupKind::Asteroid;
    group.x = x;
    group.y = y;
    group.vx = vx;
    group.vy = vy;

    const int radiusSquared = radius * radius;
    for (int localY = -radius; localY <= radius; ++localY) {
        for (int localX = -radius; localX <= radius; ++localX) {
            const int distanceSquared = localX * localX + localY * localY;
            const int clump =
                ((localX * 17 + localY * 31 + seed * 13) ^ (localX * localY + seed)) & 7;
            const int edgeNoise = clump - 3;

            if (distanceSquared > radiusSquared + edgeNoise * radius) {
                continue;
            }

            group.particles.push_back(Particle{
                .x = static_cast<std::int8_t>(localX),
                .y = static_cast<std::int8_t>(localY),
            });
        }
    }

    return group;
}

ParticleGroup World::create_bullet(
    const ParticleGroup& ship,
    std::int16_t vx,
    std::int16_t vy,
    std::int16_t xOffset) {
    ParticleGroup group;
    group.kind = GroupKind::Bullet;
    group.x = static_cast<std::int16_t>(ship.x + xOffset);
    group.y = static_cast<std::int16_t>(ship.y + kShipTipOffsetY - 3);
    group.vx = vx;
    group.vy = vy;

    // A bullet is also a group. For now it is just three vertical particles.
    group.particles.push_back(Particle{.x = 0, .y = -1});
    group.particles.push_back(Particle{.x = 0, .y = 0});
    group.particles.push_back(Particle{.x = 0, .y = 1});
    return group;
}

bool World::should_collide(GroupKind first, GroupKind second) {
    if (first == second) {
        return false;
    }

    return (first == GroupKind::Bullet && second == GroupKind::Asteroid) ||
           (first == GroupKind::Asteroid && second == GroupKind::Bullet) ||
           (first == GroupKind::Ship && second == GroupKind::Asteroid) ||
           (first == GroupKind::Asteroid && second == GroupKind::Ship);
}

int World::occupancy_index(int x, int y) {
    return y * BitScreen::kWidth + x;
}

ParticleGroup& World::ship() {
    return groups_.front();
}

const ParticleGroup& World::ship() const {
    return groups_.front();
}

void World::keep_inside_screen(ParticleGroup& group) const {
    if (group.particles.empty()) {
        return;
    }

    int minX = group.particles.front().x;
    int maxX = group.particles.front().x;
    int minY = group.particles.front().y;
    int maxY = group.particles.front().y;

    for (const auto& particle : group.particles) {
        minX = std::min(minX, static_cast<int>(particle.x));
        maxX = std::max(maxX, static_cast<int>(particle.x));
        minY = std::min(minY, static_cast<int>(particle.y));
        maxY = std::max(maxY, static_cast<int>(particle.y));
    }

    const auto minGroupX = static_cast<std::int16_t>(-minX);
    const auto maxGroupX = static_cast<std::int16_t>(BitScreen::kWidth - 1 - maxX);
    const auto minGroupY = static_cast<std::int16_t>(-minY);
    const auto maxGroupY = static_cast<std::int16_t>(BitScreen::kHeight - 1 - maxY);

    group.x = std::clamp(group.x, minGroupX, maxGroupX);
    group.y = std::clamp(group.y, minGroupY, maxGroupY);

    if (group.x == minGroupX || group.x == maxGroupX) {
        group.vx = 0;
    }
    if (group.y == minGroupY || group.y == maxGroupY) {
        group.vy = 0;
    }
}

void World::wrap_asteroid(ParticleGroup& group) const {
    group.x = static_cast<std::int16_t>(wrap_screen_coordinate(group.x));
    group.y = static_cast<std::int16_t>(wrap_screen_coordinate(group.y));
}

void World::clear_collision_map() {
    std::fill(occupancy_.begin(), occupancy_.end(), OccupancyCell{});
}

void World::build_collision_map_and_mark_collisions() {
    for (std::size_t groupIndex = 0; groupIndex < groups_.size(); ++groupIndex) {
        auto& group = groups_[groupIndex];

        for (std::size_t particleIndex = 0; particleIndex < group.particles.size();
             ++particleIndex) {
            auto& particle = group.particles[particleIndex];
            if (!particle.is_alive()) {
                continue;
            }

            int x = group.x + particle.x;
            int y = group.y + particle.y;
            if (group.kind == GroupKind::Asteroid) {
                x = wrap_screen_coordinate(x);
                y = wrap_screen_coordinate(y);
            } else if (x < 0 || x >= BitScreen::kWidth || y < 0 || y >= BitScreen::kHeight) {
                continue;
            }

            auto& cell = occupancy_[occupancy_index(x, y)];
            if (cell.groupIndex < 0) {
                cell.groupIndex = static_cast<std::int16_t>(groupIndex);
                cell.particleIndex = static_cast<std::uint16_t>(particleIndex);
                continue;
            }

            auto& otherGroup = groups_[static_cast<std::size_t>(cell.groupIndex)];
            auto& otherParticle =
                otherGroup.particles[static_cast<std::size_t>(cell.particleIndex)];

            if (!otherParticle.is_alive()) {
                cell.groupIndex = static_cast<std::int16_t>(groupIndex);
                cell.particleIndex = static_cast<std::uint16_t>(particleIndex);
                continue;
            }

            if (cell.groupIndex == static_cast<std::int16_t>(groupIndex)) {
                continue;
            }

            if (should_collide(group.kind, otherGroup.kind)) {
                particle.mark_dead();
                otherParticle.mark_dead();
                if (group.kind == GroupKind::Asteroid) {
                    group.mark_needs_split_check();
                }
                if (otherGroup.kind == GroupKind::Asteroid) {
                    otherGroup.mark_needs_split_check();
                }
                cell = {};
            }
        }
    }
}

void World::compact_dead_particles() {
    for (auto& group : groups_) {
        group.particles.erase(
            std::remove_if(
                group.particles.begin(),
                group.particles.end(),
                [](const Particle& particle) {
                    return !particle.is_alive();
                }),
            group.particles.end());
    }
}

void World::split_dirty_asteroids() {
    std::vector<std::size_t> dirtyAsteroids;
    for (std::size_t groupIndex = 0; groupIndex < groups_.size(); ++groupIndex) {
        auto& group = groups_[groupIndex];
        if (group.kind != GroupKind::Asteroid || !group.needs_split_check()) {
            continue;
        }

        group.clear_split_check();
        dirtyAsteroids.push_back(groupIndex);
    }

    if (dirtyAsteroids.empty()) {
        return;
    }

    std::vector<AsteroidSplitResult> results;
    results.reserve(dirtyAsteroids.size());

    if (dirtyAsteroids.size() == 1) {
        const auto groupIndex = dirtyAsteroids.front();
        results.push_back(split_asteroid_group(groupIndex, groups_[groupIndex]));
    } else {
        std::vector<std::future<AsteroidSplitResult>> futures;
        futures.reserve(kMaxConcurrentSplitJobs);

        for (std::size_t nextJob = 0; nextJob < dirtyAsteroids.size();) {
            futures.clear();

            // Split jobs only read existing asteroid groups. The main thread waits for
            // the results below, then applies all vector edits afterward.
            for (std::size_t jobCount = 0;
                 jobCount < kMaxConcurrentSplitJobs && nextJob < dirtyAsteroids.size();
                 ++jobCount, ++nextJob) {
                const auto groupIndex = dirtyAsteroids[nextJob];
                futures.push_back(std::async(
                    std::launch::async,
                    [this, groupIndex]() {
                        return split_asteroid_group(groupIndex, groups_[groupIndex]);
                    }));
            }

            for (auto& future : futures) {
                results.push_back(future.get());
            }
        }
    }

    std::sort(
        results.begin(),
        results.end(),
        [](const AsteroidSplitResult& left, const AsteroidSplitResult& right) {
            return left.groupIndex > right.groupIndex;
        });

    for (auto& result : results) {
        if (!result.changed || result.groupIndex >= groups_.size()) {
            continue;
        }

        if (result.replacementGroups.empty()) {
            groups_.erase(groups_.begin() + static_cast<std::ptrdiff_t>(result.groupIndex));
            continue;
        }

        groups_[result.groupIndex] = std::move(result.replacementGroups.front());
        for (std::size_t splitIndex = 1; splitIndex < result.replacementGroups.size();
             ++splitIndex) {
            groups_.push_back(std::move(result.replacementGroups[splitIndex]));
        }
    }
}

void World::remove_dead_groups() {
    groups_.erase(
        std::remove_if(
            groups_.begin(),
            groups_.end(),
            [](const ParticleGroup& group) {
                if (group.kind == GroupKind::Bullet) {
                    return group.particles.empty() ||
                           group.x < 0 ||
                           group.x >= BitScreen::kWidth ||
                           group.y < 0 ||
                           group.y >= BitScreen::kHeight;
                }

                if (group.kind == GroupKind::Asteroid) {
                    return group.particles.empty();
                }

                return false;
            }),
        groups_.end());
}

}  // namespace mobilegame
