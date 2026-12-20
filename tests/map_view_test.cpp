#include "match/arena.hpp"
#include "view/arena_view.hpp"
#include "view/setup_view.hpp"
#include "view/pixel_text.hpp"

#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <gtest/gtest.h>
#include <cmath>

namespace speedball {
namespace {
TEST(MapView, PreviewsAndPlayingFieldsPutGoalColorsAtTheSameMouths)
{
    const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface(
        SDL_CreateRGBSurfaceWithFormat(0,320,180,32,SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
    ASSERT_TRUE(surface);
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateSoftwareRenderer(surface.get()),SDL_DestroyRenderer);
    ASSERT_TRUE(renderer);
    ArenaView view(*renderer,SPEEDBALL_TEST_ASSETS);
    const auto mouth_color_at = [&](int x,int y) {
        std::array<std::uint8_t,4> pixel{};
        const SDL_Rect sample{x,y,1,1};
        EXPECT_EQ(SDL_RenderReadPixels(renderer.get(),&sample,SDL_PIXELFORMAT_RGBA32,pixel.data(),4),0);
        return pixel;
    };
    const std::array<std::uint8_t,4> green{80,255,124,255}, purple{191,84,255,255};
    SetupFrame vote{};
    vote.voting = true;
    view.draw_setup(vote);
    for (int i=0;i<arena::map_count;++i) {
        const auto id = static_cast<arena::MapId>(i);
        for (const auto& mouth : arena::layout(id).goals) {
            const float mid=(mouth.low+mouth.high)/2;
            const bool h=arena::horizontal(mouth.edge);
            const float x=h ? mid : mouth.plane, y=arena::height-(h ? mouth.plane : mid);
            EXPECT_EQ(mouth_color_at(8+(i%3)*104+std::lround(x*95/320),29+(i/3)*71+std::lround(y*47/180)),mouth.green ? green : purple);
        }
    }
    for (int i=0;i<arena::map_count;++i) {
        ArenaFrame frame{};
        frame.seat_count=0;
        frame.map=static_cast<arena::MapId>(i);
        SDL_SetRenderDrawColor(renderer.get(),0,0,0,255);
        SDL_RenderClear(renderer.get());
        view.draw_frame(frame);
        for (const auto& mouth : arena::layout(frame.map).goals) {
            const int mid=static_cast<int>((mouth.low+mouth.high)/2);
            const bool h=arena::horizontal(mouth.edge);
            EXPECT_EQ(mouth_color_at(h ? mid : mouth.plane,arena::height-(h ? mouth.plane : mid)),mouth.green ? green : purple);
        }
    }
}

TEST(MapView, MissingHumanPromptRendersForEveryCpuSetupStage)
{
    const auto make_surface = [] { return std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>(SDL_CreateRGBSurfaceWithFormat(0,320,180,32,SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface); };
    auto actual = make_surface(), expected = make_surface();
    ASSERT_TRUE(actual); ASSERT_TRUE(expected);
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(SDL_CreateSoftwareRenderer(actual.get()), SDL_DestroyRenderer);
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> reference(SDL_CreateSoftwareRenderer(expected.get()), SDL_DestroyRenderer);
    ASSERT_TRUE(renderer); ASSERT_TRUE(reference);
    ArenaView view(*renderer, SPEEDBALL_TEST_ASSETS);
    PixelFont font(*reference);
    SDL_SetRenderDrawColor(reference.get(), 0, 0, 0, 255); SDL_RenderClear(reference.get());
    font.draw(32, 68, "P2 DISCONNECTED", {229,230,234,255}, 2, 2);
    font.draw(32, 92, "CONFIRM TO REJOIN", {229,230,234,255}, 2, 2);
    std::vector<std::uint8_t> mask(320*180*4), pixels(mask.size());
    ASSERT_EQ(SDL_RenderReadPixels(reference.get(), nullptr, SDL_PIXELFORMAT_RGBA32, mask.data(), 320*4), 0);
    for (auto stage : {CpuStage::Format, CpuStage::Humans, CpuStage::Rivals, CpuStage::Maps}) {
        SCOPED_TRACE(static_cast<int>(stage));
        LobbyState lobby;
        lobby.title = false; lobby.cpu_setup.emplace(); lobby.cpu_setup->stage = stage;
        lobby.cpu_setup->mode = Mode::TwoVsTwo; lobby.cpu_setup->vacant[1] = true;
        lobby.voting = stage == CpuStage::Maps;
        auto frame = make_setup_frame(lobby);
        ASSERT_EQ(frame.missing_player, 2);
        SDL_SetRenderDrawColor(renderer.get(), 0, 0, 0, 255); SDL_RenderClear(renderer.get());
        view.draw_setup(frame);
        ASSERT_EQ(SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, pixels.data(), 320*4), 0);
        int glyph_pixels = 0, matched = 0;
        for (std::size_t i = 0; i < mask.size(); i += 4) if (mask[i] == 229 && mask[i+1] == 230 && mask[i+2] == 234) {
            ++glyph_pixels;
            if (std::equal(mask.begin()+i, mask.begin()+i+4, pixels.begin()+i)) ++matched;
        }
        ASSERT_GT(glyph_pixels, 100);
        EXPECT_EQ(matched, glyph_pixels);
    }
}

}
}
