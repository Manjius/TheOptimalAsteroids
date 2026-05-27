
#include "game/BitScreen.hpp"

#include <algorithm>

namespace mobilegame {

BitScreen::BitScreen() {
    clear(false);
}

void BitScreen::clear(bool white) {
    // 0xFF is binary 11111111, so every bit/pixel becomes white.
    // 0x00 is binary 00000000, so every bit/pixel becomes black.
    std::fill(pixels_.begin(), pixels_.end(), white ? 0xFF : 0x00);
}

void BitScreen::set_pixel(int x, int y, bool white) {
    if (!in_bounds(x, y)) {
        return;
    }

    const auto index = byte_index_for(x, y);
    const auto mask = bit_mask_for(x);

    if (white) {
        // Bitwise OR (|): each result bit becomes 1 if either side has a 1.
        // OR with the mask turns this pixel's bit on and leaves other bits alone.
        pixels_[index] |= mask;
    } else {
        // Bitwise AND (&): each result bit stays 1 only if both sides have a 1.
        // ~mask flips the mask, so this pixel's bit becomes 0 and the others stay 1.
        // AND with that flipped mask turns this pixel's bit off and leaves other bits alone.
        pixels_[index] &= static_cast<std::uint8_t>(~mask);
    }
}

bool BitScreen::in_bounds(int x, int y) {
    return x >= 0 && x < kWidth && y >= 0 && y < kHeight;
}

std::size_t BitScreen::byte_index_for(int x, int y) {
    // Move down y rows, then move x / 8 bytes across that row.
    return static_cast<std::size_t>(y * kBytesPerRow + x / kPixelsPerByte);
}

std::uint8_t BitScreen::bit_mask_for(int x) {
    // x % 8 chooses which bit inside the byte represents this pixel.
    // 1U << 0 is 00000001, 1U << 1 is 00000010, and so on.
    return static_cast<std::uint8_t>(1U << (x % kPixelsPerByte));
}

}  // namespace mobilegame
