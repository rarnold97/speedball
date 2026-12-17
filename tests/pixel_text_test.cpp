#include "view/pixel_text.hpp"

#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <gtest/gtest.h>
#include <array>
#include <memory>

namespace speedball {
namespace {
TEST(PixelText, DrawsNewDetailAtTwiceTheRasterDensityWithoutGrowingText)
{
    const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface{
        SDL_CreateRGBSurfaceWithFormat(0, 24, 16, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface};
    ASSERT_TRUE(surface);
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer{
        SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer};
    ASSERT_TRUE(renderer);
    ASSERT_EQ(SDL_RenderSetScale(renderer.get(), 2, 2), 0);
    SDL_SetRenderDrawColor(renderer.get(), 0, 0, 0, 255);
    SDL_RenderClear(renderer.get());
    PixelFont font(*renderer);
    font.draw(0, 0, "A·g", {255,255,255,255});
    std::array<std::uint32_t, 24 * 16> pixels{};
    ASSERT_EQ(SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, pixels.data(), 24 * 4), 0);
    const auto pixel = [&](int x, int y) { return pixels[y * 24 + x]; };
    const auto black = pixel(0, 11);
    bool finer_detail = false;
    for (int y = 0; y < 10; y += 2)
        for (int x = 0; x < 6; x += 2)
            if (pixel(x,y) != pixel(x+1,y) || pixel(x,y) != pixel(x,y+1)) finer_detail = true;
    EXPECT_TRUE(finer_detail);
    EXPECT_NE(pixel(10,5), black); // UTF-8 middle dot uses a single character cell.
    EXPECT_NE(pixel(18,9), black); // Lowercase descender remains inside the 10-pixel cell.
    EXPECT_EQ(pixel(18,10), black);
    EXPECT_EQ(pixel(23,5), black);

    SDL_RenderClear(renderer.get());
    font.draw(0, 0, ";:", {255,255,255,255});
    ASSERT_EQ(SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, pixels.data(), 24 * 4), 0);
    EXPECT_NE(pixel(2,2), black); // Upper dot
    EXPECT_NE(pixel(2,6), black); // Lower dot
    EXPECT_NE(pixel(1,8), black); // Descender distinguishes the semicolon from a colon
    EXPECT_EQ(pixel(9,8), black);
}
}
}
