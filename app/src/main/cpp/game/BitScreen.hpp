#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace mobilegame {

class BitScreen {
public:
    // The game lives in this fixed square world.
    // 256 x 256 bits = 8 KB of pixel memory.
    static constexpr int kWidth = 256;
    static constexpr int kHeight = 256;
    static constexpr int kPixelsPerByte = 8;
    static constexpr int kBytesPerRow = kWidth / kPixelsPerByte;

    BitScreen();

    void clear(bool white);
    void set_pixel(int x, int y, bool white);

    const std::uint8_t* packed_bytes() const {
        return pixels_.data();
    }

private:
    static bool in_bounds(int x, int y);
    static std::size_t byte_index_for(int x, int y);
    static std::uint8_t bit_mask_for(int x);

    // This is the whole 256 x 256 screen, packed into bytes.
    // One byte stores 8 horizontal pixels:
    //   bit value 0 = black pixel
    //   bit value 1 = white pixel
    // Bit 0 is the leftmost pixel inside that byte.
    std::array<std::uint8_t, kBytesPerRow * kHeight> pixels_{};
};

}  // namespace mobilegame
