#include "app/dlc_pack.hpp"
#include "match/arena.hpp"
#include "view/png_image.hpp"
#include "view/arena_view.hpp"

#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <gtest/gtest.h>

namespace speedball {
namespace {
TEST(JumpCircles, InteriorFadesLinearlyAndOverlappingCirclesBlend)
{
    const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface(
        SDL_CreateRGBSurfaceWithFormat(0, arena::width, arena::height, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
    ASSERT_TRUE(surface) << SDL_GetError();
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
    ASSERT_TRUE(renderer) << SDL_GetError();
    ArenaView view(*renderer, SPEEDBALL_TEST_ASSETS);
    ArenaFrame frame{};
    frame.seat_count = 0;
    frame.jump_circles = {{120, 95, 0, true}};
    const auto green_at = [&](int x) {
        SDL_SetRenderDrawColor(renderer.get(), 0, 0, 0, 255);
        SDL_RenderClear(renderer.get());
        view.draw_frame(frame);
        const SDL_Rect sample{x,95,1,1};
        std::array<std::uint8_t, 4> rgba{};
        EXPECT_EQ(SDL_RenderReadPixels(renderer.get(), &sample, SDL_PIXELFORMAT_RGBA32, rgba.data(), 4), 0);
        return rgba[1];
    };
    const int full = green_at(120);
    EXPECT_GT(full, 50);
    EXPECT_LT(full, 160);
    EXPECT_GT(green_at(129), 0);
    EXPECT_EQ(green_at(131), 0);
    frame.jump_circles[0].age = .875f;
    EXPECT_NEAR(green_at(120), full / 2.f, 2);
    frame.jump_circles.push_back({123, 95, .875f, true});
    EXPECT_GT(green_at(120), full / 2.f);
    frame.jump_circles[0].age = frame.jump_circles[1].age = 1.75f;
    EXPECT_EQ(green_at(120), 0);
}

TEST(SpriteResolution, KurtKeepsThinGlassesHighlightsInBothFacings)
{
    const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface(
        SDL_CreateRGBSurfaceWithFormat(0, arena::width*2, arena::height*2, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
    ASSERT_TRUE(surface);
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
    ASSERT_TRUE(renderer);
    ASSERT_EQ(SDL_RenderSetScale(renderer.get(), 2, 2), 0);
    ArenaView view(*renderer, SPEEDBALL_TEST_ASSETS);
    ArenaFrame frame{};
    frame.seat_count = 1;
    frame.seats[0] = {130, 140, 0, false, false, false, 2};
    for (const bool left : {false, true}) {
        frame.seats[0].left = left;
        SDL_SetRenderDrawColor(renderer.get(), 0, 0, 0, 255);
        SDL_RenderClear(renderer.get());
        view.draw_frame(frame);
        // Each sample spans three white source pixels and one black pixel at the edge of a lens.
        const SDL_Rect sample{(130-16)*2 + (left ? 26 : 30), (140-29)*2 + (left ? 20 : 17), 1, 1};
        std::array<std::uint8_t, 4> rgba{};
        ASSERT_EQ(SDL_RenderReadPixels(renderer.get(), &sample, SDL_PIXELFORMAT_RGBA32, rgba.data(), 4), 0);
        EXPECT_GT(static_cast<int>(rgba[0]), 210);
        EXPECT_LT(static_cast<int>(rgba[0]), 230);
        EXPECT_EQ(rgba[0], rgba[1]);
        EXPECT_EQ(rgba[1], rgba[2]);
    }
}

TEST(SpriteResolution, HighDpiRefinesEdgesAndRefreshesOnPoseChanges)
{
    constexpr int scale = 8, size = 32 * scale;
    const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface(
        SDL_CreateRGBSurfaceWithFormat(0, arena::width*scale, arena::height*scale, 32, SDL_PIXELFORMAT_RGBA32),
        SDL_FreeSurface);
    ASSERT_TRUE(surface);
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
    ASSERT_TRUE(renderer);
    ASSERT_EQ(SDL_RenderSetScale(renderer.get(), scale, scale), 0);
    ArenaView view(*renderer, SPEEDBALL_TEST_ASSETS);
    ArenaFrame frame{};
    frame.seat_count = 1;
    frame.seats[0] = {130, 140};
    const SDL_Rect bounds{(130-16)*scale, (140-29)*scale, size, size};
    const auto capture = [&] {
        SDL_SetRenderDrawColor(renderer.get(), 0, 0, 0, 255);
        SDL_RenderClear(renderer.get());
        view.draw_frame(frame);
        std::vector<std::uint32_t> pixels(size * size);
        EXPECT_EQ(SDL_RenderReadPixels(renderer.get(), &bounds, SDL_PIXELFORMAT_RGBA32, pixels.data(), size*4), 0);
        return pixels;
    };
    const auto idle = capture();
    int refined = 0;
    for (int y = 0; y < size; y += 2)
        for (int x = 0; x < size; x += 2) {
            const int i = y * size + x;
            if (idle[i] != idle[i+1] || idle[i] != idle[i+size] || idle[i] != idle[i+size+1]) ++refined;
        }
    EXPECT_GT(refined, 40); // Nearest-neighbor duplication would yield zero.
    EXPECT_TRUE(idle == capture());
    frame.seats[0].frame = 7;
    EXPECT_FALSE(idle == capture());
    frame.seats[0].frame = 0;
    frame.seats[0].left = true;
    EXPECT_FALSE(idle == capture());
    frame.seats[0].left = false;
    EXPECT_TRUE(idle == capture());
}

TEST(SpriteResolution, GameplaySamplesExtraDetailWithoutChangingSpriteFootprint)
{
    EXPECT_EQ(arena_scale_for(640), 4);
    EXPECT_EQ(arena_scale_for(1280), 4);
    EXPECT_EQ(arena_scale_for(1920), 6);
    EXPECT_EQ(arena_scale_for(2560), 8);
    EXPECT_EQ(arena_scale_for(3840), 8);
    const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface(
        SDL_CreateRGBSurfaceWithFormat(0, arena::width * arena_render_scale, arena::height * arena_render_scale,
                                       32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
    ASSERT_TRUE(surface) << SDL_GetError();
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
    ASSERT_TRUE(renderer) << SDL_GetError();
    ASSERT_EQ(SDL_RenderSetScale(renderer.get(), arena_render_scale, arena_render_scale), 0);
    ArenaView view(*renderer, SPEEDBALL_TEST_ASSETS);
    ArenaFrame frame{};
    frame.seat_count = 1;
    frame.seats[0] = {130, 140};
    view.draw_frame(frame);

    constexpr int resolution = 32 * arena_render_scale;
    const SDL_Rect sprite_bounds{(130 - 16) * arena_render_scale, (140 - 29) * arena_render_scale, resolution, resolution};
    std::vector<std::uint32_t> pixels(resolution * resolution);
    ASSERT_EQ(SDL_RenderReadPixels(renderer.get(), &sprite_bounds, SDL_PIXELFORMAT_RGBA32, pixels.data(), resolution * 4), 0);
    int subpixel_details = 0;
    for (int y = 0; y < resolution; y += 2)
        for (int x = 0; x < resolution; x += 2) {
            const int i = y * resolution + x;
            if (pixels[i] != pixels[i+1] || pixels[i] != pixels[i+resolution] || pixels[i] != pixels[i+resolution+1])
                ++subpixel_details;
        }
    EXPECT_GT(subpixel_details, 100);
}

TEST(SpriteResolution, RendersAuthoredMovementAndCompanionFramesAtTheFootPivot)
{
    constexpr int scale = 4;
    const std::filesystem::path assets = SPEEDBALL_TEST_ASSETS;
    DlcPack pack{assets.parent_path().parent_path() / "dlc/character-pack-01", {}};
    const std::array ids{"01-leather-jacket", "02-spiked-hair", "03-oval-glasses", "04-tank-top",
                         "05-backwards-cap", "06-black-leather", "07-flame-tattoos", "08-stage-mic"};
    for (std::size_t i = 0; i < pack.characters.size(); ++i)
        pack.characters[i].id = ids[i + 4];
    const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface(
        SDL_CreateRGBSurfaceWithFormat(0, arena::width * scale, arena::height * scale, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
    ASSERT_TRUE(surface);
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
    ASSERT_TRUE(renderer);
    ASSERT_EQ(SDL_RenderSetScale(renderer.get(), scale, scale), 0);
    ArenaView view(*renderer, assets, &pack);
    ArenaFrame frame{};
    frame.seat_count = 1;
    auto& pose = frame.seats[0];
    pose = {130, 140};
    constexpr int size = 128;
    const SDL_Rect dest{130 * scale - 64, 140 * scale - 116, size, size};
    std::vector<std::uint8_t> rendered(size * size * 4);
    for (std::size_t i = 0; i < ids.size(); ++i) {
        pose.character = i;
        const auto root = i < 4 ? assets : pack.root / "sprites/characters";
        for (const bool left : {false, true}) {
            pose.left = left;
            for (const bool companion : {false, true}) {
                const std::string id = ids[i];
                SCOPED_TRACE(id + (left ? " left" : " right"));
                const auto stem = id + (companion ? "-crouch-" : "-") + (left ? "left" : "right");
                const auto image = read_png(root / id / "sheets" / (stem + ".png"), companion ? 512 : 768,
                                            companion ? 256 : 512);
                const int columns = image.width / size;
                for (int cell = 0; cell < (companion ? 8 : 24); ++cell) {
                    SCOPED_TRACE(cell);
                    pose.frame = companion ? 0 : cell;
                    pose.companion_frame = companion ? cell : -1;
                    pose.crouching = companion && cell == 3;
                    pose.airborne = companion && cell >= 4;
                    SDL_SetRenderDrawColor(renderer.get(), 0, 0, 0, 255);
                    SDL_RenderClear(renderer.get());
                    view.draw_frame(frame);
                    ASSERT_EQ(SDL_RenderReadPixels(renderer.get(), &dest, SDL_PIXELFORMAT_RGBA32, rendered.data(), size * 4), 0);
                    int opaque = 0, matches = 0;
                    for (int y = 0; y < size; ++y)
                        for (int x = 0; x < size; ++x) {
                            const auto src = ((cell / columns * size + y) * image.width + cell % columns * size + x) * 4;
                            const auto dst = (y * size + x) * 4;
                            if (image.rgba[src + 3] != 255) continue;
                            ++opaque;
                            matches += image.rgba[src] == rendered[dst] && image.rgba[src + 1] == rendered[dst + 1] &&
                                       image.rgba[src + 2] == rendered[dst + 2];
                        }
                    ASSERT_GT(opaque, 0);
                    EXPECT_GE(matches, opaque * .99);
                }
            }
        }
    }
}

TEST(SpriteResolution, WrapsLongDeathQuoteInsideTheArena)
{
    const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface(
        SDL_CreateRGBSurfaceWithFormat(0, arena::width, arena::height, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
    ASSERT_TRUE(surface);
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
    ASSERT_TRUE(renderer);
    ArenaView view(*renderer, SPEEDBALL_TEST_ASSETS);
    ArenaFrame frame{};
    frame.seat_count = 0;
    frame.death_quote = true;
    frame.banner_drip = 0;
    frame.banner = "One two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen twenty.";
    view.draw_frame(frame);
    std::vector<std::uint8_t> pixels(arena::width * arena::height * 4);
    ASSERT_EQ(SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, pixels.data(), arena::width * 4), 0);
    int lines = 0;
    bool previous_has_text = false;
    for (int y = 0; y < arena::height; ++y) {
        bool has_text = false;
        for (int x = 0; x < arena::width; ++x) {
            const auto offset = (y * arena::width + x) * 4;
            if (pixels[offset] != 255 || pixels[offset + 1] != 53 || pixels[offset + 2] != 72) continue;
            EXPECT_GE(x, 8);
            EXPECT_LT(x, arena::width - 8);
            has_text = true;
        }
        lines += has_text && !previous_has_text;
        previous_has_text = has_text;
    }
    EXPECT_EQ(lines, 4);
}
}
}
