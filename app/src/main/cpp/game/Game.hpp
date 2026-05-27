#pragma once

#include "game/BitScreen.hpp"
#include "game/GameInput.hpp"
#include "world/World.hpp"

namespace mobilegame {

struct FrameInfo {
    float deltaSeconds = 0.0F;
};

class Game {
public:
    Game();

    void set_input(const GameInput& input);
    void update(const FrameInfo& frame);

    const BitScreen& screen() const {
        return screen_;
    }

private:
    GameInput input_;
    World world_;
    BitScreen screen_;
};

}  // namespace mobilegame
