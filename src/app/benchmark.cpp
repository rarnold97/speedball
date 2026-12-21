#include "app/benchmark.hpp"
#include "app/game_layer.hpp"
#include "audio/playback.hpp"

#include "Hazel/Core/Layer.h"
#include "view/arena_view.hpp"
#include "view/title_screen.hpp"
#include "view/controller_settings_view.hpp"
#include "match/arena.hpp"

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace speedball {
namespace {
ArenaFrame scripted_frame(float time)
{
    ArenaFrame frame{};
    frame.time = time;
    const float cycle = std::fmod(time, 5.f);
    for (int i = 0; i < 4; ++i) {
        const float phase = time * (2.f + .09f * i) + i * 1.5f;
        const float height = std::abs(std::sin(phase));
        frame.seats[i] = {246 + 12.f * i + 10 * std::cos(phase),
                          156 - (30.f + 10.f * i) * height,
                          18 + static_cast<int>(height * 4), std::sin(phase) > 0, i >= 2, true, static_cast<std::size_t>(i)};
        constexpr float interval = .28f;
        for (float age = std::fmod(time + i*.13f, interval); age < jump_circle_lifetime; age += interval) {
            const float older_phase = phase - age*(2.f + .09f*i);
            frame.jump_circles.push_back({246 + 12.f*i + 10*std::cos(older_phase),
                156 - (30.f + 10.f*i)*std::abs(std::sin(older_phase)), age, i >= 2});
        }
    }
    frame.ball_x = 279 + 28 * std::sin(time * 4);
    frame.ball_y = 110 + 19 * std::cos(time * 5);
    if (cycle > 4.f) {
        frame.meters[1] = 2;
        frame.dissolve = cycle - 4.f;
    }
    return frame;
}
}

int run_benchmark(const std::filesystem::path& assets, AspectRatio aspect, bool timed, bool retropie)
{
    using Clock = std::chrono::steady_clock;
    Hazel::Layer benchmark_layer("Goal mouth");
    std::unique_ptr<Playback> audio;
    const auto prefs = timed ? std::nullopt : preferences_directory();
    const auto dlc = timed ? std::nullopt : discover_dlc(assets.parent_path(), prefs);
    const auto* pack = dlc ? &*dlc : nullptr;
    GameLayer game_layer([&](Music music, std::span<const Sound> sounds) {
        if (!audio) audio = std::make_unique<Playback>(assets.parent_path() / "audio",
                                                       pack ? pack->root / "audio" : std::filesystem::path{});
        audio->update(music, sounds);
    }, aspect, prefs, pack);
    Hazel::Layer& layer = timed ? benchmark_layer : static_cast<Hazel::Layer&>(game_layer);
    std::unique_ptr<ArenaView> view;
    std::unique_ptr<TitleScreen> title_view;
    std::unique_ptr<ControllerSettingsView> settings_view;
    const auto destroy = [](SDL_Texture* t) { if (t) SDL_DestroyTexture(t); };
    std::unique_ptr<SDL_Texture, decltype(destroy)> arena_scene(nullptr, destroy), setup_scene(nullptr, destroy);
    Clock::time_point start, last_present;
    bool completed = false;
    std::vector<double> samples;
    samples.reserve(10000);
    Size last_output{};
    int last_arena_scale = 0;
    const int status = run_game(layer, window_size_for(aspect), assets.parent_path() / "icon.png", [&](SDL_Renderer& renderer, Size output) {
        const bool borderless = is_borderless(*SDL_RenderGetWindow(&renderer));
        constexpr Size scene_size{arena::width, arena::height};
        const Rect fit = borderless ? fullscreen_viewport(output, game_layer.aspect_ratio(), scene_size, game_layer.fullscreen_width_percent())
                                    : fit_viewport(output, scene_size);
        const auto setup = timed ? std::nullopt : game_layer.setup_frame();
        const auto settings = timed ? std::nullopt : game_layer.controller_settings_frame();
        if (!settings && setup && setup->title) {
            if (!title_view) title_view = std::make_unique<TitleScreen>(renderer, assets.parent_path() / "title-screen", pack);
            title_view->draw(fit, game_layer.title_elapsed_ms(), setup->mode, borderless, setup->title_choice, setup->playing_as);
            SDL_RenderPresent(&renderer);
            return true;
        }
        if (!setup || !setup->title) title_view.reset();
        if (!settings && !view) {
            view = std::make_unique<ArenaView>(renderer, assets, pack);

            SDL_RendererInfo info{};
            SDL_GetRendererInfo(&renderer, &info);
            std::cout << "renderer=" << (info.name ? info.name : "unknown") << '\n';
            start = last_present = Clock::now();
        }
        // Use the fitted drawable width, including Retina scaling and letterboxing.
        const bool menu = settings || setup;
        const int scene_scale = menu ? setup_render_scale : arena_scale_for(fit.width);
        auto& scene = menu ? setup_scene : arena_scene;
        if (!scene || (!menu && last_arena_scale != scene_scale)) {
            if (!menu) last_arena_scale = scene_scale;
            scene.reset(SDL_CreateTexture(&renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET,
                                          arena::width * scene_scale, arena::height * scene_scale));
            if (!scene) throw std::runtime_error(SDL_GetError());
        }
        // At small window sizes, keep thin outlines visible when shrinking the scene.
        const auto filter = fit.width < arena::width * scene_scale ? SDL_ScaleModeLinear : SDL_ScaleModeNearest;
        if (SDL_SetTextureScaleMode(scene.get(), filter) < 0) throw std::runtime_error(SDL_GetError());
        const auto before = Clock::now();
        const float elapsed = timed ? std::chrono::duration<float>(before - start).count() : 0.f;
        if (SDL_SetRenderTarget(&renderer, scene.get()) < 0 ||
            SDL_RenderSetScale(&renderer, scene_scale, scene_scale) < 0)
            throw std::runtime_error(SDL_GetError());
        SDL_SetRenderDrawColor(&renderer, 0, 0, 0, 255);
        SDL_RenderClear(&renderer);
        if (settings) {
            if (!settings_view) settings_view = std::make_unique<ControllerSettingsView>(renderer);
            settings_view->draw(*settings);
        } else if (timed) view->draw_frame(scripted_frame(elapsed));
        else if (setup) view->draw_setup(*setup);
        else view->draw_frame(game_layer.frame());
        if (SDL_SetRenderTarget(&renderer, nullptr) < 0 || SDL_RenderSetScale(&renderer, 1, 1) < 0)
            throw std::runtime_error(SDL_GetError());
        SDL_SetRenderDrawColor(&renderer, 0, 0, 0, 255);
        SDL_RenderClear(&renderer);

        const SDL_Rect dest{fit.x, fit.y, fit.width, fit.height};
        SDL_RenderCopy(&renderer, scene.get(), nullptr, &dest);
        SDL_RenderPresent(&renderer);
        last_output = output;
        const auto presented = Clock::now();
        if (timed && elapsed >= 5)
            samples.push_back(std::chrono::duration<double, std::milli>(presented - last_present).count());
        last_present = presented;
        completed = timed && elapsed >= 65;
        return !completed;
    }, [&] { audio.reset(); settings_view.reset(); title_view.reset(); arena_scene.reset(); setup_scene.reset(); view.reset(); },
       timed ? WindowInputSink{} : WindowInputSink{[&](LocalInputEvent event, SDL_Window& window) {
                  game_layer.on_input(event, [&] {
                      if (!toggle_borderless(window)) std::cerr << "Cannot change display mode: " << SDL_GetError() << '\n';
                  });
              }},
       [&] { return window_size_for(game_layer.aspect_ratio()); }, retropie,
       timed ? std::function<bool()>{} : std::function<bool()>{[&] { return game_layer.quit_requested(); }});
    if (timed && !samples.empty()) {
        std::cout << (completed ? "complete " : "partial ");
        std::ranges::sort(samples);
        std::cout << "output=" << last_output.width << 'x' << last_output.height << " frames=" << samples.size()
                  << " p95_ms=" << samples[(samples.size() * 95 - 1) / 100] << " worst_ms=" << samples.back() << '\n';
    }
    return status;
}
}
