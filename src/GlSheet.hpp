#pragma once
#include <cstdint>
#include <span>

// Swaps the picture inside an existing OpenGL texture. The texture keeps its
// name and the game keeps believing it has the original size, and sprites are
// placed by fractions of the sheet, so nothing moves.
//
// Mip level 0 is the sharpened picture and the last level is the untouched
// original. That gives small objects exactly the look they always had, and
// makes "show me the original" a single parameter change.
//
// All state is read back from OpenGL, so textures the game reloads are noticed.
// Every function expects the texture to be bound to GL_TEXTURE_2D.
namespace sharp::gl {
    struct Level {
        uint8_t const* rgba;
        int width, height;
    };

    // How many times larger than the original the bound texture is: 1, 2 or 4.
    int currentScale(int originalWidth);

    // Levels go from largest to the original. False if the GPU refused; the
    // texture then holds the plain original.
    bool upload(std::span<Level const> levels, bool showOriginal);

    void showOriginal(int scale, bool original);
    bool isPixelArtFiltered();
    bool repeatsX();
    bool repeatsY();
    int maxSize();
}
