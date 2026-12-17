#include "audio/playback.hpp"
#include "audio/playlist.hpp"
#include "audio/loudness.hpp"

#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_mixer.h>

#include <iostream>
#include <stdexcept>

namespace speedball {
namespace {
constexpr int default_music_volume = 56;
constexpr std::array sound_files{"sfx/player-jump.wav", "sfx/player-ball-hit.wav", "sfx/player-death.wav"};
constexpr std::array music_files{
    "title_audio.mp3", "music/Meteora Full Album - Linkin Park - 8 bit Edit [XLR3-wbITqg].mp3", "game_over_audio.mp3"};

std::string audio_path_utf8(const std::filesystem::path& path)
{
    const auto utf8 = path.u8string();
    return {reinterpret_cast<const char*>(utf8.data()), utf8.size()};
}

Mix_Music* load_music(const std::filesystem::path& path)
{
    const auto utf8 = audio_path_utf8(path);
    auto* track = Mix_LoadMUS(utf8.c_str());
    if (!track) std::cerr << utf8 << ": " << Mix_GetError() << '\n';
    return track;
}
}

void check_audio_assets(const std::filesystem::path& root)
{
    for (const auto& files : {std::span<const char* const>(sound_files), std::span<const char* const>(music_files)})
        for (const char* filename : files) {
            const auto path = root / filename;
            if (!std::filesystem::is_regular_file(path) || std::filesystem::file_size(path) == 0)
                throw std::runtime_error("Missing or empty audio asset: " + audio_path_utf8(path));
        }
}

struct Playback::Impl {
    using Chunk = std::unique_ptr<Mix_Chunk, decltype(&Mix_FreeChunk)>;
    using Track = std::unique_ptr<Mix_Music, decltype(&Mix_FreeMusic)>;
    std::array<Chunk, 3> sounds{{{nullptr, Mix_FreeChunk}, {nullptr, Mix_FreeChunk}, {nullptr, Mix_FreeChunk}}};
    std::array<Track, music_files.size()> tracks{{{nullptr, Mix_FreeMusic}, {nullptr, Mix_FreeMusic}, {nullptr, Mix_FreeMusic}}};
    Chunk fred_goal{nullptr, Mix_FreeChunk};
    Track match_track{nullptr, Mix_FreeMusic};
    struct MatchTrack { std::filesystem::path path; int volume; };
    std::vector<MatchTrack> match_tracks;
    std::optional<ShuffleCycle> shuffle;
    bool match_tracks_failed{};
    std::filesystem::path root;
    Music music{Music::None};
    bool sdl_audio{}, mixer_initialized{}, mp3_available{}, opened{};

    ~Impl()
    {
        if (opened) {
            Mix_HaltMusic();
            match_track.reset();
            Mix_HaltChannel(-1);
            for (auto& track : tracks) track.reset();
            for (auto& sound : sounds) sound.reset();
            fred_goal.reset();
            Mix_CloseAudio();
        }
        if (mixer_initialized) Mix_Quit();
        if (sdl_audio) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
};

Playback::Playback(const std::filesystem::path& root, const std::filesystem::path& dlc_audio) : impl_(std::make_unique<Impl>())
{
    impl_->root = root;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        std::cerr << "Audio disabled: " << SDL_GetError() << '\n';
        return;
    }
    impl_->sdl_audio = true;
    const int codecs = Mix_Init(MIX_INIT_MP3);
    impl_->mixer_initialized = true;
    if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 1024) != 0) {
        std::cerr << "Audio disabled: " << Mix_GetError() << '\n';
        return;
    }
    impl_->opened = true;
    Mix_AllocateChannels(16);
    constexpr std::array volumes{56, 70, 49};
    for (std::size_t i = 0; i < sound_files.size(); ++i) {
        const auto path = root / sound_files[i];
        const auto utf8 = audio_path_utf8(path);
        auto& sound = impl_->sounds[i];
        sound.reset(Mix_LoadWAV(utf8.c_str()));
        if (sound) Mix_VolumeChunk(sound.get(), volumes[i]);
        else std::cerr << utf8 << ": " << Mix_GetError() << '\n';
    }
    // Older character packs can still be used without the optional shout.
    if (!dlc_audio.empty()) {
        const auto path = dlc_audio / "sfx/fred-goal.wav";
        std::error_code ec;
        if (!std::filesystem::is_symlink(dlc_audio, ec) &&
            !std::filesystem::is_symlink(path.parent_path(), ec) &&
            std::filesystem::is_regular_file(std::filesystem::symlink_status(path, ec)) &&
            std::filesystem::file_size(path, ec) <= 1024 * 1024) {
            const auto utf8 = audio_path_utf8(path);
            impl_->fred_goal.reset(Mix_LoadWAV(utf8.c_str()));
            if (impl_->fred_goal) {
                Mix_VolumeChunk(impl_->fred_goal.get(), 70);
                Mix_ReserveChannels(1); // Keep channel zero free during simultaneous impacts and deaths.
            } else std::cerr << utf8 << ": " << Mix_GetError() << '\n';
        }
    }
    impl_->mp3_available = (codecs & MIX_INIT_MP3) != 0;
    if (impl_->mp3_available) {
        Mix_VolumeMusic(default_music_volume);
        const auto music_root = root / "music";
        const auto levels = load_track_loudness(root / "match_loudness.json");
        for (const auto& path : find_match_tracks(music_root, dlc_audio.empty() ? dlc_audio : dlc_audio / "music")) {
            const auto entry = levels.find(path.lexically_relative(music_root).generic_u8string());
            const int volume = entry == levels.end() ? default_music_volume : normalized_music_volume(entry->second);
            impl_->match_tracks.push_back({path, volume});
        }
        if (!impl_->match_tracks.empty()) impl_->shuffle.emplace(impl_->match_tracks.size(), std::random_device{}());
    }
    else std::cerr << "Music disabled: SDL_mixer could not initialize MP3 playback\n";
}

Playback::~Playback() = default;

void Playback::update(Music music, std::span<const Sound> sounds)
{
    if (!impl_->opened) return;
    const bool paused = music == Music::MatchPaused;
    const Music scene = paused ? Music::Match : music;
    if (impl_->music != scene) {
        impl_->music = scene;
        Mix_HaltMusic();
        impl_->match_track.reset();
        impl_->match_tracks_failed = false;
        if (scene != Music::None && scene != Music::Match && impl_->mp3_available) {
            const std::size_t index = scene == Music::Title ? 0 : scene == Music::Lobby ? 1 : 2;
            auto& track = impl_->tracks[index];
            if (!track) track.reset(load_music(impl_->root / music_files[index]));
            Mix_VolumeMusic(default_music_volume);
            if (track && Mix_PlayMusic(track.get(), scene == Music::GameOver ? 0 : -1) < 0)
                std::cerr << "Music playback failed: " << Mix_GetError() << '\n';
        }
    }
    if (scene == Music::Match && impl_->shuffle) {
        if (paused) {
            if (Mix_PlayingMusic() && !Mix_PausedMusic()) Mix_PauseMusic();
        } else {
            if (Mix_PausedMusic()) Mix_ResumeMusic();
            if (!Mix_PlayingMusic() && !impl_->match_tracks_failed) {
                auto& track = impl_->match_track;
                for (std::size_t attempt = 0; attempt < impl_->match_tracks.size(); ++attempt) {
                    const auto& [path, volume] = impl_->match_tracks[*impl_->shuffle->next()];
                    track.reset(load_music(path));
                    if (!track) continue;
                    Mix_VolumeMusic(volume);
                    if (Mix_PlayMusic(track.get(), 0) == 0) break;
                    std::cerr << audio_path_utf8(path) << ": " << Mix_GetError() << '\n';
                    track.reset();
                }
                impl_->match_tracks_failed = !track;
            }
        }
    }
    for (Sound cue : sounds) {
        if (cue == Sound::FredGoal) {
            if (impl_->fred_goal) Mix_PlayChannel(0, impl_->fred_goal.get(), 0);
            continue;
        }
        const auto& sound = impl_->sounds[static_cast<std::size_t>(cue)];
        if (sound) Mix_PlayChannel(-1, sound.get(), 0);
    }
}

}
