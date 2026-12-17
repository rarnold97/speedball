#include "audio/playback.hpp"
#include "audio/loudness.hpp"
#include "audio/playlist.hpp"
#include "app/game_layer.hpp"

#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_mixer.h>
#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <set>
#include <fstream>

namespace speedball {
namespace {
TEST(Audio, OptionalMusicDirectoryOnlyAddsInstalledMp3sToMatchTracks)
{
    namespace fs = std::filesystem;
    const auto base = fs::path(SPEEDBALL_TEST_AUDIO) / "music";
    const auto original = find_match_tracks(base);
    const auto temp = fs::temp_directory_path() / ("speedball-music-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(fs::create_directory(temp));
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); } } cleanup{temp};
    EXPECT_EQ(find_match_tracks(base, temp / "missing"), original);
    std::ofstream(temp / "approved.MP3").put(0);
    std::ofstream(temp / "reference.webm").put(0);
    auto expected = original;
    expected.push_back(temp / "approved.MP3");
    EXPECT_EQ(find_match_tracks(base, temp), expected);
}

TEST(Audio, RoutesMatchEventsAndStartsFinalMusicWhenTheBannerAppears)
{
    EXPECT_EQ(sound_for(EventKind::Jump), Sound::Jump);
    EXPECT_EQ(sound_for(EventKind::Impact), Sound::BallHit);
    EXPECT_EQ(sound_for(EventKind::Death), Sound::Death);
    EXPECT_FALSE(sound_for(EventKind::GoalCrossing));
    EXPECT_FALSE(sound_for(EventKind::Wrap));
    EXPECT_EQ(music_for(true, nullptr), Music::Title);
    EXPECT_EQ(music_for(false, nullptr), Music::Lobby);
    auto match = make_match(Mode::OneVsOne);
    EXPECT_EQ(music_for(false, &match), Music::Match);
    match.phase = Phase::Dissolving;
    match.winner = Side::Left;
    match.dissolve_remaining = final_message_ticks + 1;
    EXPECT_EQ(music_for(false, &match), Music::Match);
    --match.dissolve_remaining;
    EXPECT_EQ(music_for(false, &match), Music::GameOver);
    match.phase = Phase::GameOver;
    EXPECT_EQ(music_for(false, &match), Music::GameOver);
}

TEST(Audio, PlaylistUsesEveryTrackOnceAndChangesOrderEachCycle)
{
    ShuffleCycle shuffle(8, 42);
    std::vector<std::size_t> previous;
    for (int cycle = 0; cycle < 10; ++cycle) {
        std::vector<std::size_t> order;
        for (int i = 0; i < 8; ++i) {
            const auto track = shuffle.next();
            ASSERT_TRUE(track);
            EXPECT_LT(*track, 8u);
            order.push_back(*track);
        }
        EXPECT_EQ((std::set(order.begin(), order.end()).size()), 8u);
        if (!previous.empty()) {
            EXPECT_NE(order, previous);
            EXPECT_NE(order.front(), previous.back());
        }
        previous = order;
    }
}

TEST(Audio, EmptySingleAndTwoTrackPlaylists)
{
    ShuffleCycle empty(0, 42), single(1, 42), couple(2, 42);
    EXPECT_FALSE(empty.next());
    EXPECT_EQ(single.next(), 0u);
    EXPECT_EQ(single.next(), 0u);
    const auto first = couple.next(), second = couple.next();
    EXPECT_NE(first, second);
    EXPECT_EQ(couple.next(), second);
    EXPECT_EQ(couple.next(), first);
}

TEST(Audio, LoudnessCompensationMatchesQuietAndLoudTracksAndRespectsPeakHeadroom)
{
    EXPECT_EQ(normalized_music_volume({-24, -8}), 128);
    EXPECT_NEAR(normalized_music_volume({-18, -8}), 64, 1);
    EXPECT_NEAR(normalized_music_volume({-12, -8}), 32, 1);
    EXPECT_EQ(normalized_music_volume({-24, 0}), 80);
    EXPECT_EQ(normalized_music_volume({-30, -9}), 128);
}

TEST(Audio, EveryShuffledTrackHasPackagedLoudnessMeasurements)
{
    const auto root = std::filesystem::path(SPEEDBALL_TEST_AUDIO);
    const auto tracks = find_match_tracks(root / "music");
    const auto measurements = load_track_loudness(root / "match_loudness.json");
    ASSERT_FALSE(tracks.empty());
    for (const auto& path : tracks) {
        const auto key = path.lexically_relative(root / "music").generic_u8string();
        SCOPED_TRACE(reinterpret_cast<const char*>(key.c_str()));
        ASSERT_TRUE(measurements.contains(key));
        const auto levels = measurements.at(key);
        const int volume = normalized_music_volume(levels);
        ASSERT_GT(volume, 0);
        const double gain = 20 * std::log10(volume / 128.0);
        EXPECT_GE(levels.lufs + gain, -26.7);
        EXPECT_LE(levels.lufs + gain, -23.6);
        EXPECT_LE(levels.true_peak_db + gain, -4);
    }
    EXPECT_TRUE(load_track_loudness(root / "missing-loudness.json").empty());
}

TEST(Audio, OnlyTheCreditedFredScoresAChantInTwoVsTwo)
{
    const auto pack = discover_dlc(std::filesystem::path(SPEEDBALL_TEST_DLC_PACK).parent_path().parent_path(), {});
    ASSERT_TRUE(pack);
    // Replay the same left-wing scoring run with Fred as striker, teammate, or opponent.
    for (int fred : {0, 1, 2, -1}) {
        SCOPED_TRACE(fred);
        std::vector<Sound> cues;
        GameLayer game([&](Music, std::span<const Sound> sounds) {
            cues.insert(cues.end(), sounds.begin(), sounds.end());
        }, AspectRatio::SixteenByNine, {}, &*pack);
        const std::array<InputId, 4> players{{{InputKind::Keyboard, 0}, {InputKind::Keyboard, 1},
                                              {InputKind::Controller, 20}, {InputKind::Controller, 21}}};
        const auto press = [&](int seat, LocalButton button) { game.on_input({players[seat], button}); };
        press(0, LocalButton::Right);
        press(0, LocalButton::Start);
        for (int i = 0; i < 4; ++i) {
            press(i, LocalButton::Confirm);
            press(i, i < 2 ? LocalButton::Left : LocalButton::Right);
            press(i, LocalButton::Confirm);
        }
        if (fred >= 0) {
            press(fred, LocalButton::Right);
            press(fred, LocalButton::Right);
        }
        for (int i = 0; i < 4; ++i) {
            press(i, LocalButton::Confirm);
        }
        press(0, LocalButton::Start);
        for (int i = 0; i < 4; ++i) press(i, LocalButton::Confirm);
        game.OnUpdate(1.f);
        ASSERT_FALSE(game.setup_frame());
        game.OnUpdate(3.f);
        for (int i = 0; i < 4; ++i)
            ASSERT_EQ(game.frame().seats[i].character == static_cast<std::size_t>(Character::Fred), i == fred);
        press(0, LocalButton::Right);
        for (int tick = 0; tick < 400; ++tick) {
            if (tick == 80) game.on_input({players[0], LocalButton::Right, false});
            if (tick >= 39 && (tick-39) % 18 == 0) press(0, LocalButton::Up);
            game.OnUpdate(static_cast<float>(tick_seconds));
            if (game.frame().meters[1] == 3)
                ASSERT_EQ(std::ranges::count(cues, Sound::FredGoal), 0);
        }
        ASSERT_EQ(game.frame().meters[1], 2);
        EXPECT_EQ(std::ranges::count(cues, Sound::Death), 1);
        EXPECT_EQ(std::ranges::count(cues, Sound::FredGoal), fred == 0 ? 1 : 0);
    }
}

TEST(Audio, FredGoalLoadsOnlyFromTheInstalledPackAndPlaysAlongsideDeath)
{
    ASSERT_EQ(SDL_setenv("SDL_AUDIODRIVER", "dummy", 1), 0);
    SDL_SetMainReady();
    const std::array goal{Sound::FredGoal, Sound::Death};
    {
        Playback base(SPEEDBALL_TEST_AUDIO);
        base.update(Music::None, goal);
        EXPECT_EQ(Mix_Playing(-1), 1);
    }
    Playback installed(SPEEDBALL_TEST_AUDIO, std::filesystem::path(SPEEDBALL_TEST_DLC_PACK) / "audio");
    installed.update(Music::None, goal);
    EXPECT_EQ(Mix_Playing(-1), 2);
    EXPECT_EQ(Mix_Playing(0), 1);
}

TEST(Audio, GameLayerOnlyPlaysJumpAfterAnAcceptedSimulationTick)
{
    std::vector<Sound> cues;
    Music track = Music::None;
    GameLayer game([&](Music music, std::span<const Sound> sounds) {
        track = music;
        cues.insert(cues.end(), sounds.begin(), sounds.end());
    });
    constexpr InputId first{InputKind::Keyboard, 0}, second{InputKind::Keyboard, 1};
    game.OnUpdate(.1f);
    EXPECT_EQ(track, Music::Title);
    game.on_input({first, LocalButton::Confirm});
    game.OnUpdate(.1f);
    EXPECT_EQ(track, Music::Lobby);
    for (int i = 0; i < 3; ++i) game.on_input({first, LocalButton::Confirm});
    game.on_input({second, LocalButton::Confirm});
    game.on_input({second, LocalButton::Right});
    game.on_input({second, LocalButton::Confirm});
    game.on_input({second, LocalButton::Confirm});
    game.on_input({first, LocalButton::Start});
    ASSERT_TRUE(game.setup_frame());
    game.OnUpdate(.1f);
    EXPECT_EQ(track, Music::Lobby);
    game.on_input({first, LocalButton::Confirm});
    game.on_input({second, LocalButton::Confirm});
    game.OnUpdate(1.f);
    ASSERT_FALSE(game.setup_frame());
    game.OnUpdate(3.f);
    game.on_input({first, LocalButton::Up});
    game.OnUpdate(0);
    EXPECT_EQ(track, Music::Match);
    EXPECT_TRUE(cues.empty());
    game.OnUpdate(.1f);
    game.OnUpdate(.1f);
    EXPECT_EQ(cues, std::vector{Sound::Jump});
    game.on_input({first, LocalButton::Start});
    game.on_input({first, LocalButton::Up});
    game.OnUpdate(.1f);
    EXPECT_EQ(cues, std::vector{Sound::Jump});
    EXPECT_EQ(track, Music::MatchPaused);
}

TEST(Audio, EveryPackagedMatchTrackCanStart)
{
    ASSERT_EQ(SDL_setenv("SDL_AUDIODRIVER", "dummy", 1), 0);
    SDL_SetMainReady();
    Playback audio(SPEEDBALL_TEST_AUDIO);
    const auto paths = find_match_tracks(std::filesystem::path(SPEEDBALL_TEST_AUDIO) / "music");
    ASSERT_FALSE(paths.empty());
    for (const auto& path : paths) {
        const auto utf8 = path.u8string();
        SCOPED_TRACE(reinterpret_cast<const char*>(utf8.c_str()));
        const std::unique_ptr<Mix_Music, decltype(&Mix_FreeMusic)> track{
            Mix_LoadMUS(reinterpret_cast<const char*>(utf8.c_str())), Mix_FreeMusic};
        ASSERT_TRUE(track) << Mix_GetError();
        EXPECT_EQ(Mix_PlayMusic(track.get(), 0), 0) << Mix_GetError();
        Mix_HaltMusic();
    }
}

TEST(Audio, SuppliedFilesDecodeAndMusicDoesNotRestartDuringAnUnchangedScreen)
{
    ASSERT_EQ(SDL_setenv("SDL_AUDIODRIVER", "dummy", 1), 0);
    SDL_SetMainReady();
    Playback audio(SPEEDBALL_TEST_AUDIO);
    audio.update(Music::Title, {});
    ASSERT_EQ(Mix_PlayingMusic(), 1) << Mix_GetError();
    audio.update(Music::None, {});
    audio.update(Music::Lobby, {});
    ASSERT_EQ(Mix_PlayingMusic(), 1) << Mix_GetError();
    Mix_VolumeMusic(1);
    audio.update(Music::Match, {});
    ASSERT_EQ(Mix_PlayingMusic(), 1) << Mix_GetError();
    EXPECT_GT(Mix_VolumeMusic(-1), 1);
    audio.update(Music::MatchPaused, {});
    EXPECT_EQ(Mix_PausedMusic(), 1);
    audio.update(Music::Match, {});
    EXPECT_EQ(Mix_PausedMusic(), 0);
    Mix_HaltMusic();
    Mix_VolumeMusic(1);
    audio.update(Music::Match, {});
    EXPECT_EQ(Mix_PlayingMusic(), 1);
    EXPECT_GT(Mix_VolumeMusic(-1), 1);
    audio.update(Music::None, {});
    EXPECT_EQ(Mix_PlayingMusic(), 0);
    const std::array cues{Sound::Jump, Sound::BallHit, Sound::Death};
    audio.update(Music::GameOver, cues);
    ASSERT_EQ(Mix_PlayingMusic(), 1) << Mix_GetError();
    EXPECT_GE(Mix_Playing(-1), 3);
    EXPECT_EQ(Mix_VolumeMusic(-1), 56);
    Mix_HaltMusic();
    audio.update(Music::GameOver, {});
    EXPECT_EQ(Mix_PlayingMusic(), 0);
    audio.update(Music::Title, {});
    EXPECT_EQ(Mix_PlayingMusic(), 1);
}
}
}
