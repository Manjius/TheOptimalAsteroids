#include "game/Game.hpp"

namespace mobilegame {

Game::Game() {
    screen_.clear(false);
}

void Game::set_input(const GameInput& input) {
    input_ = input;
}

void Game::update(const FrameInfo& frame) {
    world_.update(frame.deltaSeconds, input_);
    screen_.clear(false);
    world_.draw_to(screen_);
}

}  // namespace mobilegame
