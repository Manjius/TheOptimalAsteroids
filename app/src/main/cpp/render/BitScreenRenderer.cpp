
#include "render/BitScreenRenderer.hpp"

#include <android/log.h>

namespace mobilegame {
namespace {

constexpr const char* kLogTag = "BitScreenRenderer";

constexpr const char* kVertexShader = R"(#version 300 es
out vec2 vUv;

void main() {
    // A single oversized triangle covers the whole viewport.
    // No vertex buffer is needed.
    vec2 position = vec2(-1.0, -1.0);
    if (gl_VertexID == 1) {
        position = vec2(3.0, -1.0);
    } else if (gl_VertexID == 2) {
        position = vec2(-1.0, 3.0);
    }

    vUv = position * 0.5 + 0.5;
    gl_Position = vec4(position, 0.0, 1.0);
}
)";

constexpr const char* kFragmentShader = R"(#version 300 es
precision highp float;
precision highp int;
precision highp usampler2D;

uniform usampler2D uPackedBits;
uniform ivec2 uScreenSize;

in vec2 vUv;
out vec4 outColor;

void main() {
    // The viewport is square, but the game world is always exactly 256 x 256.
    ivec2 pixel = ivec2(clamp(vUv, vec2(0.0), vec2(0.999999)) * vec2(uScreenSize));

    // OpenGL's vUv.y grows upward, while BitScreen y grows downward from the top.
    // Flip y here so game coordinates match normal screen coordinates.
    int sourceY = uScreenSize.y - 1 - pixel.y;

    // Each byte stores 8 horizontal pixels.
    int byteX = pixel.x / 8;
    int bitIndex = pixel.x - byteX * 8;

    // Read one packed byte, isolate one bit, then output black or white.
    uint packedByte = texelFetch(uPackedBits, ivec2(byteX, sourceY), 0).r;
    uint bit = (packedByte >> uint(bitIndex)) & 1u;

    float color = bit == 1u ? 1.0 : 0.0;
    outColor = vec4(color, color, color, 1.0);
}
)";

void log_error(const char* message) {
    __android_log_print(ANDROID_LOG_ERROR, kLogTag, "%s", message);
}

}  // namespace

BitScreenRenderer::~BitScreenRenderer() {
    shutdown();
}

bool BitScreenRenderer::initialize() {
    shutdown();

    glGenVertexArrays(1, &vao_);

    if (!create_program()) {
        shutdown();
        return false;
    }

    if (!create_texture()) {
        shutdown();
        return false;
    }

    return true;
}

void BitScreenRenderer::shutdown() {
    if (texture_ != 0) {
        glDeleteTextures(1, &texture_);
        texture_ = 0;
    }

    if (program_ != 0) {
        glDeleteProgram(program_);
        program_ = 0;
    }

    if (vao_ != 0) {
        glDeleteVertexArrays(1, &vao_);
        vao_ = 0;
    }

    packedBitsLocation_ = -1;
    screenSizeLocation_ = -1;
}

void BitScreenRenderer::render(
    const BitScreen& screen,
    const SquareViewport& viewport,
    int surfaceHeight) {
    if (program_ == 0 || texture_ == 0 || viewport.size <= 0) {
        return;
    }

    // Android measures y from the top, OpenGL measures y from the bottom.
    const int glY = surfaceHeight - viewport.y - viewport.size;

    glViewport(viewport.x, glY, viewport.size, viewport.size);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(
        GL_TEXTURE_2D,
        0,
        0,
        0,
        BitScreen::kBytesPerRow,
        BitScreen::kHeight,
        GL_RED_INTEGER,
        GL_UNSIGNED_BYTE,
        screen.packed_bytes());

    glUseProgram(program_);
    glUniform1i(packedBitsLocation_, 0);
    glUniform2i(screenSizeLocation_, BitScreen::kWidth, BitScreen::kHeight);

    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

GLuint BitScreenRenderer::compile_shader(GLenum type, const char* source) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled == GL_TRUE) {
        return shader;
    }

    char log[1024] = {};
    glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
    __android_log_print(ANDROID_LOG_ERROR, kLogTag, "Shader compile failed: %s", log);
    glDeleteShader(shader);
    return 0;
}

GLuint BitScreenRenderer::link_program(GLuint vertexShader, GLuint fragmentShader) {
    GLuint program = glCreateProgram();
    glAttachShader(program, vertexShader);
    glAttachShader(program, fragmentShader);
    glLinkProgram(program);

    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked == GL_TRUE) {
        return program;
    }

    char log[1024] = {};
    glGetProgramInfoLog(program, sizeof(log), nullptr, log);
    __android_log_print(ANDROID_LOG_ERROR, kLogTag, "Program link failed: %s", log);
    glDeleteProgram(program);
    return 0;
}

bool BitScreenRenderer::create_program() {
    GLuint vertexShader = compile_shader(GL_VERTEX_SHADER, kVertexShader);
    if (vertexShader == 0) {
        return false;
    }

    GLuint fragmentShader = compile_shader(GL_FRAGMENT_SHADER, kFragmentShader);
    if (fragmentShader == 0) {
        glDeleteShader(vertexShader);
        return false;
    }

    program_ = link_program(vertexShader, fragmentShader);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    if (program_ == 0) {
        return false;
    }

    packedBitsLocation_ = glGetUniformLocation(program_, "uPackedBits");
    screenSizeLocation_ = glGetUniformLocation(program_, "uScreenSize");
    return packedBitsLocation_ >= 0 && screenSizeLocation_ >= 0;
}

bool BitScreenRenderer::create_texture() {
    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_R8UI,
        BitScreen::kBytesPerRow,
        BitScreen::kHeight,
        0,
        GL_RED_INTEGER,
        GL_UNSIGNED_BYTE,
        nullptr);

    if (glGetError() != GL_NO_ERROR) {
        log_error("Could not create packed bit texture");
        return false;
    }

    return true;
}

}  // namespace mobilegame
