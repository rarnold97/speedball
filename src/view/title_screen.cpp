#include "view/title_screen.hpp"
#include "view/setup_view.hpp"
#include "app/dlc_pack.hpp"
#include "view/pixel_text.hpp"

#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace speedball {
namespace {
constexpr Size title_size{1280, 720};
using Texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;

Texture upload(SDL_Renderer& renderer, const PngImage& image)
{
    Texture texture(SDL_CreateTexture(&renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                                      image.width, image.height), SDL_DestroyTexture);
    if (!texture || SDL_UpdateTexture(texture.get(), nullptr, image.rgba.data(), image.width*4) < 0 ||
        SDL_SetTextureScaleMode(texture.get(), SDL_ScaleModeNearest) < 0)
        throw std::runtime_error(SDL_GetError());
    return texture;
}
}

TitleAnimation load_title_animation(const std::filesystem::path& root)
{
    const auto path = root / "animation.json";
    try {
        std::ifstream manifest(path);
        const auto json = nlohmann::json::parse(manifest);
        const auto& size = json.at("frameSize");
        TitleAnimation animation{{size.at("w"), size.at("h")}, {}, json.at("loopDurationMs")};
        const auto& frames = json.at("frames");
        if (animation.size.width != title_size.width || animation.size.height != title_size.height ||
            !json.at("loop").get<bool>() || !frames.is_array() || frames.size() != 4 || json.at("frameCount") != frames.size())
            throw std::runtime_error("expected four looping 1280x720 frames");
        std::int64_t total = 0;
        for (const auto& frame : frames) {
            TitleFrame entry{frame.at("file").get<std::string>(), {frame.at("x"), frame.at("y"), frame.at("w"), frame.at("h")},
                             frame.at("durationMs")};
            const Rect r = entry.atlas_rect;
            if (r.width != animation.size.width || r.height != animation.size.height ||
                (r.x != 0 && r.x != r.width) || (r.y != 0 && r.y != r.height) || entry.duration_ms <= 0)
                throw std::runtime_error("invalid frame rectangle or duration");
            total += entry.duration_ms;
            // An optional transition occupies the end of this beat. Legacy packs
            // still use the entire beat for the main pose.
            if (frame.contains("transition")) {
                const auto& transition = frame.at("transition");
                const int duration = transition.at("durationMs");
                if (duration <= 0 || duration >= entry.duration_ms)
                    throw std::runtime_error("invalid title transition duration");
                entry.duration_ms -= duration;
                animation.frames.push_back(std::move(entry));
                animation.frames.push_back({transition.at("file").get<std::string>(), r, duration});
            } else {
                animation.frames.push_back(std::move(entry));
            }
        }
        if (total != animation.loop_ms) throw std::runtime_error("frame durations do not match loop duration");
        return animation;
    } catch (const std::exception& error) {
        throw std::runtime_error(path.string() + ": " + error.what());
    }
}

PngImage load_title_fallback(const std::filesystem::path& root)
{
    return read_png(root / "title-screen.png", title_size.width, title_size.height);
}

std::size_t title_frame_at(const TitleAnimation& animation, double elapsed_ms)
{
    if (animation.loop_ms <= 0 || !std::isfinite(elapsed_ms) || elapsed_ms <= 0) return 0;
    double within_loop = std::fmod(elapsed_ms, animation.loop_ms);
    for (std::size_t i = 0; i < animation.frames.size(); ++i) {
        if (within_loop < animation.frames[i].duration_ms) return i;
        within_loop -= animation.frames[i].duration_ms;
    }
    return 0;
}

struct TitleScreen::Impl {
    SDL_Renderer& renderer;
    PixelFont font;
    TitleAnimation animation{title_size, {}, 0};
    std::vector<Texture> textures;
    Texture spin{nullptr, SDL_DestroyTexture};
    Rect overlay{};
    int spin_loop_ms{};
    bool animate_chester{};

    void draw_chester(Rect fit, double elapsed)
    {
        // The first two 350 ms beats are the authored inhale. The third holds
        // the singing pose and contains a single unobstructed note to reuse.
        constexpr int windup = 2100, singing = 16000, cycle = windup + singing;
        const double now = std::isfinite(elapsed) && elapsed > 0 ? elapsed : 0.;
        const double phase = std::fmod(now, cycle);
        auto* pose = textures[title_frame_at(animation, phase < windup ? phase / 3 : 700)].get();
        const auto copy = [&](SDL_Texture* tex, SDL_Rect src, SDL_Rect target) {
            const int x = target.x * fit.width / title_size.width;
            const int y = target.y * fit.height / title_size.height;
            SDL_Rect dst{fit.x+x, fit.y+y, (target.x+target.w)*fit.width/title_size.width-x,
                         (target.y+target.h)*fit.height/title_size.height-y};
            SDL_RenderCopy(&renderer, tex, &src, &dst);
        };
        for (SDL_Rect region : {SDL_Rect{900,105,370,169}, SDL_Rect{1016,274,254,156}})
            copy(pose, region, region);
        constexpr SDL_Rect note{1023,211,23,22};
        auto* singing_pose = textures[title_frame_at(animation, 700)].get();
        if (phase >= windup) copy(pose, {910,210,1,1}, note); // Remove the baked note.
        // At the seam, finish the previous phrase without spawning new notes.
        if (phase < windup && now < cycle) return;
        const double phrase = phase >= windup ? phase-windup : phase+singing;
        constexpr int interval = 320, lifetime = 960;
        SDL_SetTextureBlendMode(singing_pose, SDL_BLENDMODE_ADD); // Black is transparent on this sprite.
        for (int birth = std::min(singing/interval-1, static_cast<int>(phrase/interval))*interval;
             birth >= 0 && phrase-birth < lifetime; birth -= interval) {
            const double t = (phrase-birth)/lifetime;
            const int w = 12 + static_cast<int>(12*t);
            copy(singing_pose, note, {1080-w-static_cast<int>(145*t), 234-w/2-static_cast<int>(83*t), w, w});
        }
        SDL_SetTextureBlendMode(singing_pose, SDL_BLENDMODE_NONE);
    }

    void load(const std::filesystem::path& dir, bool expansion)
    {
        auto next = load_title_animation(dir);
        std::vector<Texture> backgrounds;
        for (const auto& frame : next.frames) {
            // Downloaded frame names must stay in this pack's frames directory.
            if (expansion && (frame.filename.parent_path() != "frames" || frame.filename.extension() != ".png"))
                throw std::runtime_error("Invalid title frame path");
            backgrounds.push_back(upload(renderer, read_png(dir / frame.filename, next.size.width, next.size.height)));
        }
        if (expansion) {
            std::ifstream input(dir / "animation.json");
            const auto metadata = nlohmann::json::parse(input);
            const auto layer = metadata.at("overlay");
            const Rect rect{layer.at("x"), layer.at("y"), layer.at("w"), layer.at("h")};
            const int duration = layer.at("loopDurationMs");
            if (layer.at("file") != "spin.png" || layer.at("columns") != 4 || layer.at("rows") != 3 ||
                rect.width != 320 || rect.height != 256 || rect.x < 0 || rect.y < 0 ||
                rect.x > title_size.width-rect.width || rect.y > title_size.height-rect.height || duration <= 0)
                throw std::runtime_error("Invalid title spin layer");
            auto atlas = upload(renderer, read_png(dir / "spin.png", rect.width*4, rect.height*3));
            if (SDL_SetTextureBlendMode(atlas.get(), SDL_BLENDMODE_BLEND) != 0)
                throw std::runtime_error(SDL_GetError());
            animate_chester = metadata.value("chesterBreathLoop", false);
            spin = std::move(atlas);
            overlay = rect;
            spin_loop_ms = duration;
        }
        animation = std::move(next);
        textures = std::move(backgrounds);
    }

    bool try_pack(const std::filesystem::path& dir)
    {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(dir / "animation.json", ec)) return false;
        try {
            load(dir, true);
            return true;
        } catch (const std::exception& error) {
            std::cerr << "Skipping DLC title: " << error.what() << '\n';
            return false;
        }
    }
};

TitleScreen::TitleScreen(SDL_Renderer& renderer, const std::filesystem::path& root, const DlcPack* pack)
    : impl_(new Impl{renderer, PixelFont(renderer)})
{
    if (pack && impl_->try_pack(pack->root / "title-screen")) return;
    try {
        impl_->load(root, false);
    } catch (const std::exception& error) {
        std::cerr << "Using static title: " << error.what() << '\n';
        impl_->textures.push_back(upload(renderer, load_title_fallback(root)));
    }
}

TitleScreen::~TitleScreen() = default;

void TitleScreen::draw(Rect fit, double elapsed_ms, Mode mode, bool borderless, TitleChoice choice, std::string_view playing_as)
{
    constexpr Size ui{320, 180};

    SDL_Rect destination{fit.x, fit.y, fit.width, fit.height};
    auto* renderer = &impl_->renderer;
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    const auto index = title_frame_at(impl_->animation, elapsed_ms);
    SDL_RenderCopy(renderer, impl_->textures[index].get(), nullptr, &destination);
    if (impl_->animate_chester) impl_->draw_chester(fit, elapsed_ms);
    if (impl_->spin) {
        const double phase = std::isfinite(elapsed_ms) && elapsed_ms > 0
            ? std::fmod(elapsed_ms, impl_->spin_loop_ms) / impl_->spin_loop_ms : 0.;
        const int cell = static_cast<int>(phase * 12);
        const auto r = impl_->overlay;
        const SDL_Rect src{cell % 4 * r.width, cell / 4 * r.height, r.width, r.height};
        const SDL_Rect dst{fit.x + r.x * fit.width / title_size.width, fit.y + r.y * fit.height / title_size.height,
                           r.width * fit.width / title_size.width, r.height * fit.height / title_size.height};
        SDL_RenderCopy(renderer, impl_->spin.get(), &src, &dst);
    }
    const float output_x = static_cast<float>(fit.width) / ui.width;
    const float output_y = static_cast<float>(fit.height) / ui.height;
    const auto text = [&](int cx, int y, std::string_view label, SDL_Color ink, float scale = 1.f) {
        const float x = cx - (label.size()*pixel_text_advance - 1)*scale/2;
        impl_->font.draw(fit.x+x*output_x, fit.y+y*output_y, label, ink, scale*output_x, scale*output_y);
    };
    constexpr SDL_Color selected{212, 144, 255, 255}, dim{161, 158, 170, 255}, white{255,255,255,255};
    if (impl_->spin) {
        text(280, 11, "DLC INSTALLED", selected);
        text(280, 19, "A NU PERSPECTIVE", white);
    }

    text(36, 170, "A/D or arrows", dim);
    text(65, 170, "<", white);
    text(88, 168, mode == Mode::OneVsOne ? "[1v1]" : "1v1", mode == Mode::OneVsOne ? selected : dim, 1.7f);
    text(232, 168, mode == Mode::TwoVsTwo ? "[2v2]" : "2v2", mode == Mode::TwoVsTwo ? selected : dim, 1.7f);
    text(255, 170, ">", white);
    text(273, 170, "D-pad", dim);
    constexpr std::array<std::string_view, 6> choices{"LOCAL", "CPU", "Create profile", "Select profile", "High Score Leaderboard", "Quit Game"};
    for (int i = 0; i < 6; ++i)
        impl_->font.draw(fit.x + 8 * output_x, fit.y + (3 + i * 5) * output_y,
                         choices[i], static_cast<int>(choice) == i ? selected : white,
                         .75f * output_x, .75f * output_y);
    if (!playing_as.empty()) {
        auto shown = profile_name_window(playing_as, 0, 48);
        if (shown.more) shown.text = profile_name_window(playing_as, 0, 47).text + ">";
        text(160, 158, shown.text, white);
    }
    text(160, 168, "UP/DN ENTER/A:OK", white);
    text(36, 175, borderless ? "B/Q: FULL" : "B/Q: WINDOW", selected);
    text(290, 175, "F1/TOP: PADS", white);
    text(160, 175, "F/SLASH/PAD X:LEADERBOARD", white);
}

}
