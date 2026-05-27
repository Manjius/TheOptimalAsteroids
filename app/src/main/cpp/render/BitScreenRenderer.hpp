#pragma once

#include <GLES3/gl3.h>

#include "game/BitScreen.hpp"

namespace mobilegame {

struct SquareViewport {
    // x/y are measured from the top-left of the Android screen.
    int x = 0;
    int y = 0;
    int size = 0;
};

class BitScreenRenderer {
public:
    BitScreenRenderer() = default;

    BitScreenRenderer(const BitScreenRenderer&) = delete;
    BitScreenRenderer& operator=(const BitScreenRenderer&) = delete;

    ~BitScreenRenderer();

    bool initialize();
    void shutdown();

    void render(const BitScreen& screen, const SquareViewport& viewport, int surfaceHeight);

private:
    static GLuint compile_shader(GLenum type, const char* source);
    static GLuint link_program(GLuint vertexShader, GLuint fragmentShader);

    bool create_program();
    bool create_texture();

    GLuint program_ = 0;
    GLuint texture_ = 0;
    GLuint vao_ = 0;
    GLint packedBitsLocation_ = -1;
    GLint screenSizeLocation_ = -1;
};

}  // namespace mobilegame
