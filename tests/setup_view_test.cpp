#include "view/setup_view.hpp"
#include "app/game_layer.hpp"

#include "app/dlc_pack.hpp"
#include "view/pixel_text.hpp"
#include "view/arena_view.hpp"
#include "view/title_screen.hpp"

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <limits>

#include <gtest/gtest.h>

namespace speedball {
namespace {
TEST(ProfileView, SpaceGlyphHasVisibleName)
{
    ProfilePanel panel{};
    panel.page = ProfilePage::Create;
    panel.glyph = ' ';
    const auto lines = profile_lines(panel);
    EXPECT_TRUE(std::ranges::any_of(lines, [](const auto& line) { return line.text == "CHARACTER: SPACE"; }));
}

TEST(ProfileView, TitleEditorShowsOwnerSpecificControlsWithinBounds)
{
    struct Case { InputId owner; std::string_view edit, finish; };
    const std::array cases{
        Case{{InputKind::Keyboard, 0}, "A/D: LETTER  SPACE: ADD  W: DELETE", "E: SAVE  Q: CANCEL"},
        Case{{InputKind::Keyboard, 1}, "LEFT/RIGHT: LETTER  ENTER: ADD  UP: DELETE", "RSHIFT: SAVE  BACKSPACE: CANCEL"},
        Case{{InputKind::Controller, 42}, "D-PAD: LETTER  A: ADD  UP: DELETE", "START: SAVE  B: CANCEL"},
    };
    for (const auto& test : cases) {
        GameLayer game;
        for (auto button : {LocalButton::Down, LocalButton::Down, LocalButton::Confirm}) game.on_input({test.owner, button});
        ASSERT_TRUE(game.setup_frame()->profiles);
        ASSERT_EQ(game.setup_frame()->profiles->page, ProfilePage::Create);
        const auto lines = profile_lines(*game.setup_frame()->profiles);
        auto surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>(SDL_CreateRGBSurfaceWithFormat(0, 320, 180, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
        auto mask_surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>(SDL_CreateRGBSurfaceWithFormat(0, 320, 180, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
        ASSERT_TRUE(surface); ASSERT_TRUE(mask_surface);
        auto renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>(SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
        auto mask_renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>(SDL_CreateSoftwareRenderer(mask_surface.get()), SDL_DestroyRenderer);
        ASSERT_TRUE(renderer); ASSERT_TRUE(mask_renderer);
        ArenaView view(*renderer, SPEEDBALL_TEST_ASSETS);
        view.draw_setup(*game.setup_frame());
        PixelFont font(*mask_renderer);
        SDL_SetRenderDrawColor(mask_renderer.get(), 0, 0, 0, 255); SDL_RenderClear(mask_renderer.get());
        constexpr SDL_Color ink{229, 230, 234, 255};
        font.draw(6, 27, test.edit, ink); font.draw(6, 34, test.finish, ink);
        std::vector<std::uint8_t> pixels(320 * 180 * 4), mask(pixels.size());
        ASSERT_EQ(SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, pixels.data(), 320 * 4), 0);
        ASSERT_EQ(SDL_RenderReadPixels(mask_renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, mask.data(), 320 * 4), 0);
        int glyphs = 0, matched = 0;
        for (std::size_t i = 0; i < mask.size(); i += 4) if (mask[i] == ink.r && mask[i+1] == ink.g && mask[i+2] == ink.b) {
            ++glyphs;
            if (std::equal(mask.begin()+i, mask.begin()+i+4, pixels.begin()+i)) ++matched;
        }
        ASSERT_GT(glyphs, 40); EXPECT_EQ(matched, glyphs);
        EXPECT_TRUE(std::ranges::any_of(lines, [&](const auto& line) { return line.text == test.edit; }));
        EXPECT_TRUE(std::ranges::any_of(lines, [&](const auto& line) { return line.text == test.finish; }));
        for (const auto& line : lines) {
            EXPECT_LE(line.x + line.text.size() * pixel_text_advance * line.scale, 320.f);
            EXPECT_LE(line.y + pixel_text_height * line.scale, 180.f);
        }
    }
}

TEST(ProfileView, UnicodeFallbackWindowsNeverSplitTokens)
{
    const std::string name = "A\xc3\xab\xf0\x9f\x98\x80#B";
    auto window = profile_name_window(name, 0, 8);
    EXPECT_EQ(window.text, "A");
    EXPECT_TRUE(window.more);
    window = profile_name_window(name, 1, 8);
    EXPECT_EQ(window.text, "<U-00EB>");
    EXPECT_TRUE(window.more);
    window = profile_name_window(name, 2, 9);
    EXPECT_EQ(window.text, "<U-1F600>");
    EXPECT_TRUE(window.more);
    window = profile_name_window(name, 3, 9);
    EXPECT_EQ(window.text, "<U-0023>B");
    EXPECT_FALSE(window.more);
    ProfilePanel panel{};
    panel.page = ProfilePage::Leaderboard;
    panel.rows = {Profile{.id = std::numeric_limits<std::uint64_t>::max(), .name = name,
                          .wins = std::numeric_limits<std::uint64_t>::max(), .losses = std::numeric_limits<std::uint64_t>::max()}};
    const auto lines = profile_lines(panel);
    EXPECT_TRUE(std::ranges::any_of(lines, [](const auto& line) { return line.text.find("A<U-00EB><U-1F600><U-0023>B") != std::string::npos; }));
    for (const auto& line : lines) {
        EXPECT_LE(line.x + line.text.size() * pixel_text_advance * line.scale, 320.f);
        EXPECT_LE(line.y + pixel_text_height * line.scale, 180.f);
    }
}

TEST(ProfileView, MaximumIdAndTotalsKeepNameOnTotalsLine)
{
    const auto maximum = std::numeric_limits<std::uint64_t>::max();
    ProfilePanel panel{};
    panel.page = ProfilePage::Leaderboard;
    panel.rows = {Profile{.id = maximum, .name = "Start\xf4\x8f\xbf\xbf" "End", .wins = maximum, .losses = maximum}};
    for (std::size_t offset : {0u, 5u}) {
        panel.name_offset = offset;
        const auto lines = profile_lines(panel);
        const auto totals = std::ranges::find_if(lines, [](const auto& line) {
            return line.text.find("W:18446744073709551615 L:18446744073709551615") != std::string::npos;
        });
        ASSERT_NE(totals, lines.end());
        EXPECT_NE(totals->text.find(offset == 0 ? "Start" : "<U-10FFFF>End"), std::string::npos);
        EXPECT_TRUE(std::ranges::any_of(lines, [](const auto& line) { return line.text.find("ID:18446744073709551615") != std::string::npos; }));
        for (const auto& line : lines) {
            EXPECT_LE(line.x + line.text.size() * pixel_text_advance * line.scale, 320.f);
            EXPECT_LE(line.y + pixel_text_height * line.scale, 180.f);
        }
    }
    EXPECT_GE(profile_name_width(panel.rows[0]), 10u);
    panel.rows[0].name = std::string(40, 'A') + "\xf4\x8f\xbf\xbf" "End";
    bool saw_scalar = false, reached_end = false;
    for (panel.name_offset = 0; panel.name_offset < 50; ++panel.name_offset) {
        const auto window = profile_name_window(panel.rows[0].name, panel.name_offset, profile_name_width(panel.rows[0]));
        const auto lines = profile_lines(panel);
        const auto totals = std::ranges::find_if(lines, [](const auto& line) {
            return line.text.find("W:18446744073709551615 L:18446744073709551615") != std::string::npos;
        });
        ASSERT_NE(totals, lines.end());
        EXPECT_NE(totals->text.find(window.text), std::string::npos);
        EXPECT_EQ(std::ranges::count(window.text, '<'), std::ranges::count(window.text, '>'));
        saw_scalar |= window.text.find("<U-10FFFF>") != std::string::npos;
        if (!window.more) { reached_end = true; break; }
    }
    EXPECT_TRUE(saw_scalar);
    EXPECT_TRUE(reached_end);
}

TEST(ProfileView, ReadablePages)
{
    ProfilePanel panel{};
    panel.page = ProfilePage::Leaderboard;
    auto lines = profile_lines(panel);
    ASSERT_FALSE(lines.empty());
    EXPECT_TRUE(std::ranges::any_of(lines, [](const auto& line) { return line.text == "NO PROFILES YET"; }));
    panel.rows.push_back(Profile{.id = 1, .name = "Alex", .wins = 12, .losses = 23});
    lines = profile_lines(panel);
    EXPECT_TRUE(std::ranges::any_of(lines, [](const auto& line) { return line.text.find("Alex") != std::string::npos && line.text.find("12") != std::string::npos; }));
    for (const auto& line : lines) {
        EXPECT_GE(line.x, 0.f); EXPECT_GE(line.y, 0.f); EXPECT_GE(line.scale, 1.f);
        EXPECT_LE(line.x + line.text.size() * 4 * line.scale, 320.f);
        EXPECT_LE(line.y + 5 * line.scale, 180.f);
    }
}

void expect_layout(const std::vector<ProfileLine>& lines)
{
    float bottom = 0;
    for (const auto& line : lines) {
        constexpr std::string_view supported = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789[]?!'&,.:;/-<>%";
        EXPECT_EQ(line.text.find_first_not_of(supported), std::string::npos) << line.text;
        EXPECT_GE(line.x, 0.f);
        EXPECT_GE(line.y, bottom);
        EXPECT_GE(line.scale, 1.f);
        EXPECT_LE(line.x + line.text.size() * pixel_text_advance * line.scale, 320.f);
        EXPECT_LE(line.y + pixel_text_height * line.scale, 180.f);
        bottom = line.y + pixel_text_height * line.scale;
    }
}

bool contains(const std::vector<ProfileLine>& lines, std::string_view text)
{
    return std::ranges::any_of(lines, [&](const auto& line) { return line.text.find(text) != std::string::npos; });
}

TEST(ProfileView, FullRowsAndControlsStayReadable)
{
    ProfilePanel panel{};
    panel.page = ProfilePage::Leaderboard;
    auto lines = profile_lines(panel);
    expect_layout(lines);
    EXPECT_TRUE(contains(lines, "NO PROFILES YET"));
    EXPECT_TRUE(contains(lines, "BACK"));

    Profile a{.id = 1, .name = "Alex", .wins = 12345678901234567890ULL, .losses = 12345678901234567890ULL};
    a.by_character.fill(12345678901234567890ULL);
    panel.rows = {a, Profile{.id = 2, .name = "Alex"}, Profile{.id = 3, .name = "Zoe"}};
    lines = profile_lines(panel);
    expect_layout(lines);
    EXPECT_TRUE(contains(lines, "Alex ID:1 W:12345678901234567890 L:12345678901234567890"));
    EXPECT_TRUE(contains(lines, "Alex ID:2"));
    EXPECT_TRUE(std::ranges::any_of(lines, [](const auto& line) { return line.text.find("Layne:12345678901234567890") != std::string::npos && line.text.find("Kurt:12345678901234567890") != std::string::npos; }));
    for (auto name : character_names)
        EXPECT_TRUE(contains(lines, std::string(name) + ":12345678901234567890")) << name;
    panel.cursor = 2;
    lines = profile_lines(panel);
    expect_layout(lines);
    EXPECT_TRUE(contains(lines, "Zoe ID:3"));
    EXPECT_TRUE(contains(lines, "PAGE"));

    panel.rows = {Profile{.id = std::numeric_limits<std::uint64_t>::max(), .name = "Alex", .wins = std::numeric_limits<std::uint64_t>::max(), .losses = std::numeric_limits<std::uint64_t>::max()}};
    panel.cursor = 0;
    panel.name_offset = 1;
    lines = profile_lines(panel);
    expect_layout(lines);
    EXPECT_TRUE(contains(lines, "ID:18446744073709551615"));
    EXPECT_TRUE(contains(lines, "lex W:18446744073709551615 L:18446744073709551615"));
    panel.rows = {a, Profile{.id = 2, .name = "Alex"}, Profile{.id = 3, .name = "Zoe"}};
    panel.name_offset = 0;
    panel.page = ProfilePage::Picker;
    panel.player = 1;
    panel.cursor = 0;
    lines = profile_lines(panel);
    expect_layout(lines);
    EXPECT_TRUE(contains(lines, "GUEST"));
    EXPECT_TRUE(contains(lines, "CREATE PROFILE"));
    EXPECT_TRUE(contains(lines, "Alex ID:1"));
    EXPECT_TRUE(contains(lines, "Alex ID:2"));
    EXPECT_TRUE(contains(lines, "LEFT/RIGHT"));
    for (int i = 4; i <= 22; ++i) panel.rows.push_back(Profile{.id = static_cast<ProfileId>(i), .name = "More" + std::to_string(i)});
    panel.cursor = 20;
    lines = profile_lines(panel);
    expect_layout(lines);
    EXPECT_TRUE(contains(lines, "More19 ID:19"));
    EXPECT_TRUE(contains(lines, "21/24"));
    panel.page = ProfilePage::Create;
    panel.draft = std::string(100, 'A') + "TAIL";
    panel.message = "NAME REQUIRED";
    lines = profile_lines(panel);
    expect_layout(lines);
    EXPECT_TRUE(contains(lines, "TAIL"));
    EXPECT_TRUE(contains(lines, "NAME REQUIRED"));
    EXPECT_TRUE(contains(lines, "START"));
}

TEST(ProfileView, SoftwareRendererShowsModalInsteadOfLobbyAtBothRatios)
{
    for (const Size output : {Size{640, 480}, Size{640, 360}}) {
        const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface(
            SDL_CreateRGBSurfaceWithFormat(0, output.width, output.height, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
        ASSERT_TRUE(surface);
        const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
        ASSERT_TRUE(renderer);
        const std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> scene(
            SDL_CreateTexture(renderer.get(), SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, 1280, 720), SDL_DestroyTexture);
        ASSERT_TRUE(scene);
        ArenaView view(*renderer, SPEEDBALL_TEST_ASSETS);
        SetupFrame frame{};
        frame.profiles = ProfilePanel{.page = ProfilePage::Leaderboard};
        const auto capture = [&] {
            EXPECT_EQ(SDL_SetRenderTarget(renderer.get(), scene.get()), 0);
            EXPECT_EQ(SDL_RenderSetScale(renderer.get(), 4, 4), 0);
            view.draw_setup(frame);
            EXPECT_EQ(SDL_SetRenderTarget(renderer.get(), nullptr), 0);
            EXPECT_EQ(SDL_RenderSetScale(renderer.get(), 1, 1), 0);
            SDL_SetRenderDrawColor(renderer.get(), 0, 0, 0, 255);
            SDL_RenderClear(renderer.get());
            const auto fit = fit_viewport(output, {320, 180});
            const SDL_Rect dst{fit.x, fit.y, fit.width, fit.height};
            EXPECT_EQ(SDL_RenderCopy(renderer.get(), scene.get(), nullptr, &dst), 0);
            std::vector<std::uint8_t> pixels(output.width * output.height * 4);
            EXPECT_EQ(SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, pixels.data(), output.width * 4), 0);
            return pixels;
        };
        const auto empty = capture();
        frame.voting = true;
        EXPECT_EQ(empty, capture());
        frame.profiles->rows.push_back(Profile{.id = 1, .name = "Alex", .wins = 1});
        EXPECT_NE(empty, capture());
    }
}

TEST(ProfileView, TitleHintDoesNotOverwriteSelectedModeAtEitherRatio)
{
    for (const Size output : {Size{1280, 960}, Size{1280, 720}}) {
        const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface(SDL_CreateRGBSurfaceWithFormat(0, output.width, output.height, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
        const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> mask_surface(SDL_CreateRGBSurfaceWithFormat(0, output.width, output.height, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
        ASSERT_TRUE(surface); ASSERT_TRUE(mask_surface);
        const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
        const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> mask_renderer(SDL_CreateSoftwareRenderer(mask_surface.get()), SDL_DestroyRenderer);
        ASSERT_TRUE(renderer); ASSERT_TRUE(mask_renderer);
        TitleScreen view(*renderer, SPEEDBALL_TEST_TITLE);
        PixelFont font(*mask_renderer);
        const auto fit = fit_viewport(output, {320, 180});
        constexpr SDL_Color selected{212, 144, 255, 255};
        for (const auto mode : {Mode::OneVsOne, Mode::TwoVsTwo}) {
            view.draw(fit, 350, mode, false);
            SDL_SetRenderDrawColor(mask_renderer.get(), 0, 0, 0, 255);
            SDL_RenderClear(mask_renderer.get());
            const float cx = mode == Mode::OneVsOne ? 88.f : 232.f;
            const auto label = mode == Mode::OneVsOne ? "[1v1]" : "[2v2]";
            font.draw(fit.x + (cx - (5 * pixel_text_advance - 1) * 1.7f / 2) * 4, fit.y + 168 * 4,
                      label, selected, 1.7f * 4, 1.7f * 4);
            std::vector<std::uint8_t> actual(output.width * output.height * 4), mask(actual.size());
            ASSERT_EQ(SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, actual.data(), output.width * 4), 0);
            ASSERT_EQ(SDL_RenderReadPixels(mask_renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, mask.data(), output.width * 4), 0);
            int selected_pixels = 0, overwritten = 0;
            for (std::size_t i = 0; i < mask.size(); i += 4) if (mask[i] == 212 && mask[i+1] == 144 && mask[i+2] == 255) {
                ++selected_pixels;
                if (actual[i] != 212 || actual[i+1] != 144 || actual[i+2] != 255) ++overwritten;
            }
            EXPECT_GT(selected_pixels, 0);
            EXPECT_EQ(overwritten, 0) << "mode " << static_cast<int>(mode) << " height " << output.height;
            SDL_SetRenderDrawColor(mask_renderer.get(), 0, 0, 0, 255);
            SDL_RenderClear(mask_renderer.get());
            constexpr std::string_view hint = "F/SLASH/PAD X:LEADERBOARD";
            font.draw(fit.x + (160.f - (hint.size() * pixel_text_advance - 1) / 2) * 4,
                      fit.y + 175 * 4, hint, SDL_Color{255, 255, 255, 255}, 4, 4);
            ASSERT_EQ(SDL_RenderReadPixels(mask_renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, mask.data(), output.width * 4), 0);
            int hint_pixels = 0, missing = 0;
            for (std::size_t i = 0; i < mask.size(); i += 4) if (mask[i] == 255 && mask[i+1] == 255 && mask[i+2] == 255) {
                ++hint_pixels;
                if (actual[i] != 255 || actual[i+1] != 255 || actual[i+2] != 255) ++missing;
            }
            EXPECT_GT(hint_pixels, 0);
            EXPECT_EQ(missing, 0);
        }
    }
}

TEST(ProfileView, ReadyPromptDoesNotOverwriteFourthSeatAtEitherRatio)
{
    for (const Size output : {Size{1280, 960}, Size{1280, 720}}) {
        const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface(SDL_CreateRGBSurfaceWithFormat(0, output.width, output.height, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
        ASSERT_TRUE(surface);
        const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
        ASSERT_TRUE(renderer);
        const std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> scene(SDL_CreateTexture(renderer.get(), SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, 1280, 720), SDL_DestroyTexture);
        ASSERT_TRUE(scene);
        ArenaView view(*renderer, SPEEDBALL_TEST_ASSETS);
        LobbyState lobby{false, Mode::TwoVsTwo};
        for (int i = 0; i < 4; ++i) {
            lobby.seats[i].input = InputId{InputKind::Controller, i};
            lobby.seats[i].team = i < 2 ? Side::Left : Side::Right;
            lobby.seats[i].locked = true;
        }
        auto frame = make_setup_frame(lobby);
        ASSERT_TRUE(frame.ready);
        frame.seat_status[3] = "LongProfileNameForPlayerFour:P4 LOCKED";
        const auto fit = fit_viewport(output, {320, 180});
        const auto capture = [&] {
            EXPECT_EQ(SDL_SetRenderTarget(renderer.get(), scene.get()), 0);
            EXPECT_EQ(SDL_RenderSetScale(renderer.get(), 4, 4), 0);
            SDL_SetRenderDrawColor(renderer.get(), 0, 0, 0, 255); SDL_RenderClear(renderer.get());
            view.draw_setup(frame);
            EXPECT_EQ(SDL_SetRenderTarget(renderer.get(), nullptr), 0);
            EXPECT_EQ(SDL_RenderSetScale(renderer.get(), 1, 1), 0);
            SDL_SetRenderDrawColor(renderer.get(), 0, 0, 0, 255); SDL_RenderClear(renderer.get());
            const SDL_Rect dst{fit.x, fit.y, fit.width, fit.height};
            EXPECT_EQ(SDL_RenderCopy(renderer.get(), scene.get(), nullptr, &dst), 0);
            std::vector<std::uint8_t> pixels(output.width * output.height * 4);
            EXPECT_EQ(SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, pixels.data(), output.width * 4), 0);
            return pixels;
        };
        const auto ready = capture();
        frame.ready = false;
        const auto not_ready = capture();
        int changed = 0;
        for (int y = fit.y + 168 * 4; y < fit.y + 173 * 4; ++y)
            for (int x = fit.x + 163 * 4; x < fit.x + 320 * 4; ++x) {
                const auto index = (y * output.width + x) * 4;
                changed += !std::equal(ready.begin() + index, ready.begin() + index + 4, not_ready.begin() + index);
            }
        EXPECT_EQ(changed, 0) << "height " << output.height;
        int green_pixels = 0;
        for (int y = fit.y + 174 * 4; y < fit.y + 179 * 4; ++y)
            for (int x = fit.x + 6 * 4; x < fit.x + 122 * 4; ++x) {
                const auto index = (y * output.width + x) * 4;
                green_pixels += ready[index] == 80 && ready[index+1] == 255 && ready[index+2] == 124;
            }
        EXPECT_GT(green_pixels, 0);
    }
}

TEST(SetupView, FullBiosFitInTheirCards)
{
    const auto frame = make_setup_frame(LobbyState{false, Mode::TwoVsTwo});
    constexpr std::array<std::string_view, 4> endings{
        "a pile of them bones. Again.", "his wounded hand.", "he thinks he is ugly.", "the legendary spoonman."};
    for (std::size_t i = 0; i < frame.cards.size(); ++i) {
        const auto& card = frame.cards[i];
        EXPECT_TRUE(card.description.ends_with(endings[i]));
        ASSERT_FALSE(card.description_lines.empty());
        EXPECT_LE((card.description_lines.size() - 1) * bio_line_pitch + 5, card.description_bounds.height);
        std::string joined;
        for (const auto line : card.description_lines) {
            if (!joined.empty()) joined += ' ';
            joined += line;
            EXPECT_LE(static_cast<int>(line.size()) * bio_character_width, card.description_bounds.width);
        }
        EXPECT_EQ(joined, card.description);
        EXPECT_LE(card.portrait.x + card.portrait.width, card.description_bounds.x);
    }
}

TEST(SetupView, FourDuplicatePicksFitWithoutCoveringCardContent)
{
    LobbyState lobby{false, Mode::TwoVsTwo};
    for (int i = 0; i < 4; ++i) {
        auto& seat = lobby.seats[i];
        seat.input = InputId{InputKind::Controller, i};
        seat.team = i < 2 ? Side::Left : Side::Right;
        seat.locked = true;
    }
    const auto frame = make_setup_frame(lobby);
    EXPECT_TRUE(frame.ready);
    EXPECT_EQ(frame.cards[0].name, "Layne");
    EXPECT_EQ(frame.cards[2].name, "Kurt");
    EXPECT_EQ(frame.cards[3].name, "Chris");
    const auto& card = frame.cards[0];
    ASSERT_EQ(card.badge_count, 4);
    EXPECT_EQ(card.badges[0].label, "P1 · PURPLE");
    EXPECT_EQ(card.badges[3].label, "P4 · GREEN");
    for (const auto& badge : card.badges) {
        EXPECT_GE(badge.bounds.x, card.bounds.x);
        EXPECT_LE(badge.bounds.x + badge.bounds.width, card.bounds.x + card.bounds.width);
        EXPECT_GE(badge.bounds.y, card.portrait.y + card.portrait.height);
        EXPECT_GE(badge.bounds.y, card.description_bounds.y + card.description_bounds.height);
        EXPECT_LE(badge.bounds.y + badge.bounds.height, card.bounds.y + card.bounds.height);
    }
    EXPECT_LE(card.badges[0].bounds.x + card.badges[0].bounds.width, card.badges[1].bounds.x);
    EXPECT_LE(card.badges[0].bounds.y + card.badges[0].bounds.height, card.badges[2].bounds.y);
    lobby.seats[0].locked = false;
    const auto browsing = make_setup_frame(lobby);
    EXPECT_FALSE(browsing.ready);
    EXPECT_FALSE(browsing.cards[0].badges[0].locked);
}

TEST(SetupView, DlcBioPagesFitAndCycleWithoutLosingText)
{
    LobbyState lobby{false};
    lobby.roster_page = 1;
    DlcPack pack{};
    auto& character = pack.characters[3];
    character.bio_name = "Long Bio";
    for (int i = 0; i < 140; ++i) character.bio += std::to_string(i) + " ";
    character.bio += "end";
    auto frame = make_setup_frame(lobby, &pack);
    ASSERT_GT(frame.bio_pages, 1u);
    std::string joined;
    for (; lobby.bio_page < frame.bio_pages; ++lobby.bio_page) {
        frame = make_setup_frame(lobby, &pack);
        const auto& card = frame.cards[3];
        EXPECT_EQ(card.character, 7);
        EXPECT_EQ(card.name, "Long Bio");
        ASSERT_FALSE(card.description_lines.empty());
        EXPECT_LE((card.description_lines.size()-1)*bio_line_pitch + 5, card.description_bounds.height);
        for (auto line : card.description_lines) {
            if (!joined.empty()) joined += ' ';
            joined += line;
        }
    }
    EXPECT_EQ(joined, character.bio);
    EXPECT_EQ(make_setup_frame(lobby, &pack).bio_page, 0u);
}
}
}
