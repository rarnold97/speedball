#include "view/title_screen.hpp"
#include "view/pixel_text.hpp"
#include "app/game_layer.hpp"

#include <gtest/gtest.h>

#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <algorithm>
#include <chrono>
#include "app/dlc_pack.hpp"

namespace speedball {
namespace {
TEST(TitleScreen, SelectsExactManifestFrameBoundariesAndWraps)
{
    const auto animation = load_title_animation(SPEEDBALL_TEST_TITLE);
    ASSERT_EQ(animation.frames.size(), 4u);
    EXPECT_EQ(animation.size.width, 1280);
    EXPECT_EQ(animation.size.height, 720);
    EXPECT_EQ(animation.frames[3].atlas_rect, (Rect{1280,720,1280,720}));
    EXPECT_EQ(title_frame_at(animation, 0), 0u);
    EXPECT_EQ(title_frame_at(animation, 349.9), 0u);
    EXPECT_EQ(title_frame_at(animation, 350), 1u);
    EXPECT_EQ(title_frame_at(animation, 700), 2u);
    EXPECT_EQ(title_frame_at(animation, 1050), 3u);
    EXPECT_EQ(title_frame_at(animation, 1400), 0u);
    EXPECT_EQ(title_frame_at(animation, 1750), 1u);
    EXPECT_EQ(fit_viewport({960,720}, animation.size), (Rect{0,90,960,540}));
}


TEST(TitleScreen, InstalledPackTurnsAboveStepsAndFallsBackIfIncomplete)
{
    namespace fs = std::filesystem;
    const fs::path base = SPEEDBALL_TEST_TITLE;
    const auto pack = fs::path(SPEEDBALL_TEST_DLC_PACK);
    const auto staging = fs::temp_directory_path() /
        ("speedball-title-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    ASSERT_TRUE(fs::create_directory(staging));
    struct Cleanup {
        fs::path dir;
        ~Cleanup() { std::error_code ec; fs::remove_all(dir, ec); }
    } cleanup{staging};
    const auto root = staging / "base";
    fs::create_directory(root);
    fs::copy(base / "frames", root / "frames", fs::copy_options::recursive);
    fs::copy_file(base / "animation.json", root / "animation.json");
    const auto installed = staging / "dlc/character-pack-01/title-screen";
    fs::create_directories(installed.parent_path());
    fs::copy(pack / "title-screen", installed, fs::copy_options::recursive);
    const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface(
        SDL_CreateRGBSurfaceWithFormat(0, 1280, 720, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
    ASSERT_TRUE(surface);
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
    ASSERT_TRUE(renderer);
    constexpr int bytes = 1280 * 672 * 4;
    const auto capture = [&](TitleScreen& screen, double time) {
        screen.draw({0,0,1280,720}, time, Mode::TwoVsTwo, false);
        SDL_Rect area{0,0,1280,672};
        std::vector<std::uint8_t> rgba(bytes);
        EXPECT_EQ(SDL_RenderReadPixels(renderer.get(), &area, SDL_PIXELFORMAT_RGBA32, rgba.data(), 1280*4), 0);
        return rgba;
    };
    DlcPack selected{};
    selected.root = installed.parent_path();
    TitleScreen unselected(*renderer, root);
    {
        TitleScreen screen(*renderer, root, &selected);
        auto still = load_title_fallback(installed);
        still.rgba.resize(bytes);
        const auto first = capture(screen, 0);
        // The installed label is live UI in the upper right, separate from the art.
        int status_pixels = 0;
        for (int y = 0; y < 672; ++y) {
            const int start = y*1280*4;
            const int width = y < 104 ? 960 : 1280;
            for (int x = 0; x < width; ++x) {
                if (y >= 12 && y < 128 && x >= 32 && x < 300) continue; // title menu overlay
                ASSERT_TRUE(std::equal(first.begin()+start+x*4, first.begin()+start+x*4+4, still.rgba.begin()+start+x*4));
            }
            for (int x = width; x < 1280; ++x) {
                if (first[start+x*4] != still.rgba[start+x*4]) ++status_pixels;
            }
        }
        EXPECT_GT(status_pixels, 100);
        EXPECT_FALSE(first == capture(screen, 2800));
        const auto turning = capture(screen, 250);
        EXPECT_FALSE(first == turning);
        EXPECT_TRUE(std::equal(first.begin()+368*1280*4, first.end(), turning.begin()+368*1280*4));
        const auto changed = [](const auto& a, const auto& b, SDL_Rect area) {
            for (int y = area.y; y < area.y + area.h; ++y) {
                const auto offset = (y * 1280 + area.x) * 4;
                if (!std::equal(a.begin()+offset, a.begin()+offset+area.w*4, b.begin()+offset)) return true;
            }
            return false;
        };
        const auto midway = capture(screen, 600);
        const auto bob = capture(screen, 700);
        EXPECT_FALSE(changed(first, turning, {900, 110, 205, 80})); // Air moves toward Chester.
        for (SDL_Rect area : {SDL_Rect{55, 310, 185, 110}}) {
            EXPECT_TRUE(changed(first, midway, area));
            EXPECT_TRUE(changed(midway, bob, area));
            EXPECT_TRUE(changed(first, bob, area));
        }
        const SDL_Rect singer{1016, 110, 250, 318};
        EXPECT_FALSE(changed(first, capture(screen, 524), singer));
        EXPECT_TRUE(changed(first, capture(screen, 2099), singer));
        EXPECT_TRUE(changed(capture(screen, 2100), capture(screen, 17900), {910, 100, 150, 145}));
        EXPECT_TRUE(changed(first, capture(screen, 18100), {910, 100, 150, 145})); // Tail crosses into inhale.
        EXPECT_FALSE(changed(capture(screen, 1000), capture(screen, 19100), {900, 105, 360, 165}));
        EXPECT_FALSE(changed(first, bob, {75, 455, 150, 90})); // Fred keeps his feet planted.
        bool head_changed = false;
        for (int y = 440; y < 550; ++y) {
            const int offset = (y*1280+1080)*4;
            head_changed |= !std::equal(first.begin()+offset, first.begin()+offset+90*4, bob.begin()+offset);
        }
        EXPECT_TRUE(head_changed);
    }
    fs::remove(installed / "spin.png");
    TitleScreen fallback(*renderer, root, &selected);
    auto original = read_png(base / "frames/title-01.png", 1280, 720);
    original.rgba.resize(bytes);
    for (const auto& image : {capture(unselected, 350), capture(fallback, 350)})
        for (int y = 0; y < 672; ++y) for (int x = 0; x < 1280; ++x) {
            if (y >= 12 && y < 128 && x >= 32 && x < 300) continue;
            const auto offset = (y * 1280 + x) * 4;
            ASSERT_TRUE(std::equal(image.begin()+offset, image.begin()+offset+4, original.rgba.begin()+offset));
        }
}

TEST(TitleScreen, StaticFallbackIsFullSize)
{
    const auto fallback = load_title_fallback(SPEEDBALL_TEST_TITLE);
    EXPECT_EQ(fallback.width, 1280);
    EXPECT_EQ(fallback.height, 720);
    EXPECT_EQ(fallback.rgba.size(), 1280u * 720u * 4u);
}
TEST(TitleScreen, DrawsNativeArtAndBottomPromptInsideFourByThreeBars)
{
    constexpr Size output{1280, 960};
    const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface(
        SDL_CreateRGBSurfaceWithFormat(0, output.width, output.height, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
    ASSERT_TRUE(surface) << SDL_GetError();
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
    ASSERT_TRUE(renderer) << SDL_GetError();
    TitleScreen view(*renderer, SPEEDBALL_TEST_TITLE);
    view.draw(fit_viewport(output, {320,180}), 350, Mode::OneVsOne, false);
    const auto read = [&](SDL_Rect rect) {
        std::vector<std::uint8_t> pixels(rect.w * rect.h * 4);
        EXPECT_EQ(SDL_RenderReadPixels(renderer.get(), &rect, SDL_PIXELFORMAT_RGBA32, pixels.data(), rect.w * 4), 0);
        return pixels;
    };
    constexpr int art_rows = 672; // Includes the characters' feet above the black footer.
    const auto drawn = read({0,120,1280,art_rows});
    const auto animation = load_title_animation(SPEEDBALL_TEST_TITLE);
    const auto source = read_png(std::filesystem::path(SPEEDBALL_TEST_TITLE) / animation.frames[1].filename, 1280, 720);
    for (int y = 0; y < art_rows; ++y) for (int x = 0; x < 1280; ++x) {
        if (y >= 12 && y < 128 && x >= 32 && x < 300) continue;
        const auto offset = (y * 1280 + x) * 4;
        ASSERT_TRUE(std::equal(drawn.begin()+offset, drawn.begin()+offset+4, source.rgba.begin()+offset));
    }
    EXPECT_EQ(read({640,119,1,1}), (std::vector<std::uint8_t>{0,0,0,255}));
    EXPECT_EQ(read({640,840,1,1}), (std::vector<std::uint8_t>{0,0,0,255}));
    constexpr SDL_Rect mode_bounds{280,792,150,40};
    const auto mode = read(mode_bounds);
    const std::array<std::uint8_t, 4> highlight{212,144,255,255};
    int highlighted_rows = 0;
    for (int y = 0; y < mode_bounds.h; ++y) {
        for (int x = 0; x < mode_bounds.w; ++x) {
            if (std::equal(highlight.begin(), highlight.end(), mode.begin() + (y * mode_bounds.w + x) * 4)) {
                ++highlighted_rows;
                break;
            }
        }
    }
    EXPECT_EQ(highlighted_rows, 34); // 5 font pixels at 1.7x, rendered at 4x native output scale.
    const auto prompt = read({460,816,360,20});
    EXPECT_GT(std::ranges::count(prompt, std::uint8_t{255}), 360 * 20); // More than the opaque alpha channel.
}

TEST(TitleScreen, ShowsExplicitConfirmForLocalAndCpu)
{
    auto surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>(SDL_CreateRGBSurfaceWithFormat(0,320,180,32,SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
    auto expected = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>(SDL_CreateRGBSurfaceWithFormat(0,320,180,32,SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
    ASSERT_TRUE(surface); ASSERT_TRUE(expected);
    auto renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>(SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
    auto reference = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>(SDL_CreateSoftwareRenderer(expected.get()), SDL_DestroyRenderer);
    ASSERT_TRUE(renderer); ASSERT_TRUE(reference);
    TitleScreen view(*renderer, SPEEDBALL_TEST_TITLE);
    PixelFont font(*reference);
    const std::array<std::string_view, 6> labels{"LOCAL", "CPU", "Create profile", "Select profile", "High Score Leaderboard", "Quit Game"};
    for (int choice = 0; choice < 6; ++choice) {
        SCOPED_TRACE(choice);
        view.draw({0,0,320,180}, 350, Mode::OneVsOne, false, static_cast<TitleChoice>(choice), "Playing as: A");
        std::vector<std::uint8_t> mask(320*180*4), pixels(mask.size());
        ASSERT_EQ(SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, pixels.data(), 320*4), 0);
        for (int row = 0; row < 6; ++row) {
            SCOPED_TRACE(row);
            const auto label = labels[row];
            const SDL_Color ink = row == choice ? SDL_Color{212,144,255,255} : SDL_Color{255,255,255,255};
            SDL_SetRenderDrawColor(reference.get(),0,0,0,255); SDL_RenderClear(reference.get());
            font.draw(8, 3 + row * 5, label, ink, .75f, .75f);
            ASSERT_EQ(SDL_RenderReadPixels(reference.get(), nullptr, SDL_PIXELFORMAT_RGBA32, mask.data(), 320*4), 0);
            int glyphs = 0, matched = 0;
            for (std::size_t i=0; i<mask.size(); i+=4) if (mask[i] == ink.r && mask[i+1] == ink.g && mask[i+2] == ink.b) {
                ++glyphs;
                if (std::equal(mask.begin()+i, mask.begin()+i+4, pixels.begin()+i)) ++matched;
            }
            ASSERT_GT(glyphs, 5);
            EXPECT_EQ(matched, glyphs);
        }
    }
    for (const auto& [label, y] : std::array<std::pair<std::string_view, int>, 2>{{{"Playing as: A", 158}, {"UP/DN ENTER/A:OK", 168}}}) {
        constexpr SDL_Color white{255,255,255,255};
        SDL_SetRenderDrawColor(reference.get(),0,0,0,255); SDL_RenderClear(reference.get());
        font.draw(160 - (label.size()*pixel_text_advance - 1)/2, y, label, white);
        view.draw({0,0,320,180}, 350, Mode::OneVsOne, false, TitleChoice::Local, "Playing as: A");
        std::vector<std::uint8_t> mask(320*180*4), pixels(mask.size());
        ASSERT_EQ(SDL_RenderReadPixels(reference.get(), nullptr, SDL_PIXELFORMAT_RGBA32, mask.data(), 320*4), 0);
        ASSERT_EQ(SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, pixels.data(), 320*4), 0);
        int glyphs = 0, matched = 0;
        for (std::size_t i=0; i<mask.size(); i+=4) if (mask[i] == 255 && mask[i+1] == 255 && mask[i+2] == 255) {
            ++glyphs;
            if (std::equal(mask.begin()+i, mask.begin()+i+4, pixels.begin()+i)) ++matched;
        }
        ASSERT_GT(glyphs, 40);
        EXPECT_EQ(matched, glyphs);
    }

}

TEST(TitleScreen, UpperLeftMenuIsVisibleOverBaseAndAnimatedDlcAtBothRatios)
{
    const std::array<std::string_view, 6> labels{"LOCAL", "CPU", "Create profile", "Select profile", "High Score Leaderboard", "Quit Game"};
    DlcPack pack{}; pack.root = SPEEDBALL_TEST_DLC_PACK;
    for (const Size output : {Size{1280, 960}, Size{1280, 720}})
    for (const DlcPack* selected_pack : {static_cast<const DlcPack*>(nullptr), static_cast<const DlcPack*>(&pack)}) {
        auto surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>(SDL_CreateRGBSurfaceWithFormat(0, output.width, output.height, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
        auto mask_surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>(SDL_CreateRGBSurfaceWithFormat(0, output.width, output.height, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
        ASSERT_TRUE(surface); ASSERT_TRUE(mask_surface);
        auto renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>(SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
        auto reference = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>(SDL_CreateSoftwareRenderer(mask_surface.get()), SDL_DestroyRenderer);
        ASSERT_TRUE(renderer); ASSERT_TRUE(reference);
        TitleScreen view(*renderer, SPEEDBALL_TEST_TITLE, selected_pack);
        PixelFont font(*reference);
        const auto fit = fit_viewport(output, {320, 180});
        for (int choice = 0; choice < 6; ++choice) {
            view.draw(fit, 700, Mode::OneVsOne, false, static_cast<TitleChoice>(choice), "Playing as: A");
            std::vector<std::uint8_t> pixels(output.width * output.height * 4), mask(pixels.size());
            ASSERT_EQ(SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, pixels.data(), output.width * 4), 0);
            SDL_SetRenderDrawColor(reference.get(), 0, 0, 0, 255); SDL_RenderClear(reference.get());
            for (int row = 0; row < 6; ++row) {
                const SDL_Color color = row == choice ? SDL_Color{212,144,255,255} : SDL_Color{255,255,255,255};
                font.draw(fit.x + 8 * 4, fit.y + (3 + row * 5) * 4, labels[row], color, 3, 3);
            }
            ASSERT_EQ(SDL_RenderReadPixels(reference.get(), nullptr, SDL_PIXELFORMAT_RGBA32, mask.data(), output.width * 4), 0);
            int count = 0, matched = 0;
            for (std::size_t i = 0; i < mask.size(); i += 4) if ((mask[i] == 255 && mask[i+1] == 255 && mask[i+2] == 255) || (mask[i] == 212 && mask[i+1] == 144 && mask[i+2] == 255)) {
                ++count;
                if (std::equal(mask.begin()+i, mask.begin()+i+4, pixels.begin()+i)) ++matched;
            }
            ASSERT_GT(count, 100);
            EXPECT_EQ(matched, count);
        }
    }
}

TEST(TitleScreen, LongPlayingAsIsClippedWithMarkerAtBothRatios)
{
    for (const Size output : {Size{1280, 960}, Size{1280, 720}}) {
        auto surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>(SDL_CreateRGBSurfaceWithFormat(0, output.width, output.height, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
        auto expected = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>(SDL_CreateRGBSurfaceWithFormat(0, output.width, output.height, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
        ASSERT_TRUE(surface); ASSERT_TRUE(expected);
        auto renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>(SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
        auto reference = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>(SDL_CreateSoftwareRenderer(expected.get()), SDL_DestroyRenderer);
        ASSERT_TRUE(renderer); ASSERT_TRUE(reference);
        TitleScreen view(*renderer, SPEEDBALL_TEST_TITLE);
        PixelFont font(*reference);
        const auto fit = fit_viewport(output, {320, 180});
        view.draw(fit, 350, Mode::OneVsOne, false, TitleChoice::SelectProfile, "Playing as: " + std::string(100, 'A'));
        SDL_SetRenderDrawColor(reference.get(), 0, 0, 0, 255); SDL_RenderClear(reference.get());
        const std::string label = "Playing as: " + std::string(35, 'A') + ">";
        font.draw(fit.x + (160.f - (label.size() * pixel_text_advance - 1) / 2.f) * 4, fit.y + 158 * 4,
                  label, SDL_Color{255,255,255,255}, 4, 4);
        std::vector<std::uint8_t> pixels(output.width * output.height * 4), mask(pixels.size());
        ASSERT_EQ(SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, pixels.data(), output.width * 4), 0);
        ASSERT_EQ(SDL_RenderReadPixels(reference.get(), nullptr, SDL_PIXELFORMAT_RGBA32, mask.data(), output.width * 4), 0);
        int count = 0, matched = 0;
        for (std::size_t i = 0; i < mask.size(); i += 4) if (mask[i] == 255 && mask[i+1] == 255 && mask[i+2] == 255) {
            ++count;
            if (std::equal(mask.begin()+i, mask.begin()+i+4, pixels.begin()+i)) ++matched;
        }
        ASSERT_GT(count, 40);
        EXPECT_EQ(matched, count);
    }
}

TEST(TitleScreen, SdlEnterConfirmsTheHighlightedChoice)
{
    for (const auto ratio : {AspectRatio::FourByThree, AspectRatio::SixteenByNine})
    for (int choice = 0; choice < 6; ++choice) {
        GameLayer game({}, ratio);
        LocalInput input;
        const auto send = [&](SDL_Keycode key) {
            SDL_Event event{};
            event.type = SDL_KEYDOWN;
            event.key.keysym.sym = key;
            input.dispatch(event, [&](LocalInputEvent e) { game.on_input(e); });
        };
        for (int i = 0; i < choice; ++i) send(SDLK_DOWN);
        ASSERT_EQ(game.setup_frame()->title_choice, static_cast<TitleChoice>(choice));
        send(SDLK_RETURN);
        ASSERT_TRUE(game.setup_frame());
        EXPECT_EQ(game.setup_frame()->title, choice == 5);
        if (choice == 5) {
            EXPECT_TRUE(game.quit_requested());
        } else if (choice >= 2) {
            ASSERT_TRUE(game.setup_frame()->profiles);
            EXPECT_EQ(game.setup_frame()->profiles->page, choice == 2 ? ProfilePage::Create : choice == 3 ? ProfilePage::Picker : ProfilePage::Leaderboard);
            if (choice == 4) {
                send(SDLK_BACKSPACE);
                EXPECT_TRUE(game.setup_frame()->title);
                EXPECT_EQ(game.setup_frame()->title_choice, TitleChoice::Leaderboard);
            }
        } else {
            EXPECT_EQ(game.setup_frame()->cpu_setup.has_value(), choice == 1);
            if (choice == 1) EXPECT_EQ(game.setup_frame()->cpu_setup->stage, CpuStage::Format);
        }
    }
}

}
}
