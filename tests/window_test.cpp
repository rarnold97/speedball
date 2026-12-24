#include "platform/window.hpp"

#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <gtest/gtest.h>
#include <memory>

namespace speedball {

#ifdef SPEEDBALL_STEAM_DECK
TEST(Viewport, DeckStartsWideWithFortyPixelBarsOnTheHandheldScreen)
{
    EXPECT_EQ(fullscreen_viewport({1280,800}, initial_aspect, {320,180}), (Rect{0,40,1280,720}));
}
#endif

TEST(Viewport, CentersWideArenaInFourByThreeOutput)
{
    EXPECT_EQ(fit_viewport({640, 480}, {320, 180}), (Rect{0, 60, 640, 360}));
}

TEST(Viewport, UsesFullMatchingOutput)
{
    EXPECT_EQ(fit_viewport({640, 360}, {320, 180}), (Rect{0, 0, 640, 360}));
}

TEST(Viewport, BorderlessDesktopPreservesChosenAspectBeforeFittingArena)
{
    EXPECT_EQ(fullscreen_viewport({1920,1080}, AspectRatio::FourByThree, {320,180}), (Rect{240,135,1440,810}));
    EXPECT_EQ(fullscreen_viewport({1920,1080}, AspectRatio::SixteenByNine, {320,180}), (Rect{0,0,1920,1080}));
}

TEST(Viewport, CrtWidthSqueezesTheFittedImageWithoutChangingItsHeight)
{
    EXPECT_EQ(fullscreen_viewport({1920,1080}, AspectRatio::FourByThree, {320,180}, 90), (Rect{312,135,1296,810}));
    EXPECT_EQ(fullscreen_viewport({640,480}, AspectRatio::FourByThree, {320,180}, 70), (Rect{96,60,448,360}));
    EXPECT_EQ(fullscreen_viewport({1920,1080}, AspectRatio::SixteenByNine, {320,180}, 99), (Rect{9,0,1901,1080}));
    EXPECT_EQ(fullscreen_viewport({1,1}, AspectRatio::SixteenByNine, {320,180}, 70), (Rect{0,0,1,1}));
    EXPECT_EQ(fullscreen_viewport({0,0}, AspectRatio::FourByThree, {320,180}, 70), Rect{});
}

TEST(WindowMode, HandheldAndRetroPieStartFullscreenButOnlyRetroPieHasF10Exit)
{
    SDL_Event key{};
    key.type = SDL_KEYDOWN;
    key.key.keysym.sym = SDLK_F10;
    for (bool enabled : {false, true}) {
        EXPECT_EQ(launch_window_flags(enabled) & SDL_WINDOW_FULLSCREEN_DESKTOP,
                  enabled || steam_deck_build ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0u);
        RetroPieExit shortcut{enabled};
        shortcut.observe(key, 0);
        EXPECT_EQ(shortcut.exit_requested(0), enabled);
    }
}

TEST(WindowMode, TogglesDesktopFullscreenAndRestoresWindowedSize)
{
    SDL_SetMainReady();
    ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_VIDEODRIVER, "dummy", SDL_HINT_OVERRIDE));
    struct Hint { ~Hint() { SDL_ResetHint(SDL_HINT_VIDEODRIVER); } } hint;
    ASSERT_EQ(SDL_VideoInit("dummy"), 0) << SDL_GetError();
    struct Video { ~Video() { SDL_VideoQuit(); } } video;
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("test", 0, 0, 512, 384, SDL_WINDOW_RESIZABLE), SDL_DestroyWindow);
    ASSERT_TRUE(window) << SDL_GetError();
    EXPECT_FALSE(is_borderless(*window));
    ASSERT_TRUE(toggle_borderless(*window)) << SDL_GetError();
    EXPECT_EQ(SDL_GetWindowFlags(window.get()) & SDL_WINDOW_FULLSCREEN_DESKTOP, SDL_WINDOW_FULLSCREEN_DESKTOP);
    ASSERT_TRUE(toggle_borderless(*window)) << SDL_GetError();
    EXPECT_EQ(SDL_GetWindowFlags(window.get()) & SDL_WINDOW_FULLSCREEN, 0u);
    Size size{};
    SDL_GetWindowSize(window.get(), &size.width, &size.height);
    EXPECT_EQ(size, (Size{512,384}));
}

TEST(Viewport, SkipsInvalidDimensions)
{
    EXPECT_EQ(fit_viewport({0, 0}, {320, 180}), Rect{});
    EXPECT_EQ(fit_viewport({640, 480}, {320, -1}), Rect{});
}

}
