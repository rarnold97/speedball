#include "platform/window.hpp"
#include "view/png_image.hpp"

#include "Hazel/Core/Layer.h"
#include "Hazel/Events/ApplicationEvent.h"

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace speedball {
namespace {
constexpr int icon_size = 256;

struct FocusLost final : Hazel::Event {
    static Hazel::EventType GetStaticType() { return Hazel::EventType::WindowLostFocus; }
    Hazel::EventType GetEventType() const override { return GetStaticType(); }
    const char* GetName() const override { return "WindowLostFocus"; }
    EVENT_CLASS_CATEGORY(Hazel::EventCategoryApplication)
};

}

Rect fit_viewport(Size drawable, Size arena)
{
    if (drawable.width <= 0 || drawable.height <= 0 || arena.width <= 0 || arena.height <= 0)
        return {};

    int width = drawable.width;
    int height = drawable.height;
    const auto scaled_height = std::int64_t{width} * arena.height / arena.width;
    if (scaled_height <= height && std::int64_t{width} * arena.height <= std::int64_t{height} * arena.width)
        height = std::max(1, static_cast<int>(scaled_height));
    else
        width = std::max(1, static_cast<int>(std::int64_t{height} * arena.width / arena.height));
    return {(drawable.width - width) / 2, (drawable.height - height) / 2, width, height};
}

Rect fullscreen_viewport(Size desktop, AspectRatio aspect, Size scene, int width_percent)
{
    const auto outer = fit_viewport(desktop, window_size_for(aspect));
    auto fit = fit_viewport({outer.width, outer.height}, scene);
    if (fit.width > 0) {
        const int percent = std::clamp(width_percent, min_fullscreen_width_percent, max_fullscreen_width_percent);
        const int width = std::max(1, static_cast<int>((std::int64_t{fit.width} * percent + 50) / 100));
        fit.x += (fit.width - width) / 2;
        fit.width = width;
    }
    fit.x += outer.x;
    fit.y += outer.y;
    return fit;
}

std::uint32_t launch_window_flags(bool retropie)
{
    return SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI |
           (retropie || steam_deck_build ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
}

void RetroPieExit::observe(const SDL_Event& event, std::uint64_t now)
{
    if (!enabled_) return;
    if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_F10) keyboard_exit_ = true;
    if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) pads_.clear();
    if (event.type == SDL_CONTROLLERDEVICEREMOVED) pads_.erase(event.cdevice.which);
    if (event.type != SDL_CONTROLLERBUTTONDOWN && event.type != SDL_CONTROLLERBUTTONUP) return;
    const auto button = event.cbutton.button;
    if (button != SDL_CONTROLLER_BUTTON_START && button != SDL_CONTROLLER_BUTTON_BACK) return;
    auto& hold = pads_[event.cbutton.which];
    bool& pressed = button == SDL_CONTROLLER_BUTTON_START ? hold.start : hold.back;
    if (!pressed && event.type == SDL_CONTROLLERBUTTONDOWN) hold.since = now;
    pressed = event.type == SDL_CONTROLLERBUTTONDOWN;
}

bool RetroPieExit::exit_requested(std::uint64_t now) const
{
    return keyboard_exit_ || std::ranges::any_of(pads_, [now](const auto& entry) {
        const auto& hold = entry.second;
        return hold.start && hold.back && now - hold.since >= 1000;
    });
}

bool is_borderless(SDL_Window& window)
{
    return (SDL_GetWindowFlags(&window) & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN_DESKTOP;
}

bool toggle_borderless(SDL_Window& window)
{
    return SDL_SetWindowFullscreen(&window, is_borderless(window) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP) == 0;
}

void check_window_icon(const std::filesystem::path& icon_path)
{
    read_png(icon_path, icon_size, icon_size);
}

int run_game(Hazel::Layer& layer, Size window_size, const std::filesystem::path& icon_path,
             const std::function<bool(SDL_Renderer&, Size)>& draw,
             const std::function<void()>& release, const WindowInputSink& input,
             const std::function<Size()>& preferred_size, bool retropie, const std::function<bool()>& quit_requested)
{
    SDL_SetMainReady();
#ifdef __linux__
    SDL_setenv("SDL_VIDEO_X11_WMCLASS", "speedball", 0);
    SDL_setenv("SDL_VIDEO_WAYLAND_WMCLASS", "speedball", 0);
#endif
    if (SDL_Init(SDL_INIT_VIDEO | ((input || retropie) ? SDL_INIT_GAMECONTROLLER : 0)) < 0) {
        std::cerr << SDL_GetError() << '\n';
        return 1;
    }
    struct Session { ~Session() { SDL_Quit(); } } session;
    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{
        SDL_CreateWindow("Speedball", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, window_size.width, window_size.height,
                         launch_window_flags(retropie)), SDL_DestroyWindow};
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer{
        window ? SDL_CreateRenderer(window.get(), -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : nullptr,
        SDL_DestroyRenderer};
    if (!renderer) {
        std::cerr << SDL_GetError() << '\n';
        return 1;
    }

    try {
        auto image = read_png(icon_path, icon_size, icon_size);
        const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> icon{
            SDL_CreateRGBSurfaceWithFormatFrom(image.rgba.data(), image.width, image.height, 32,
                                              image.width * 4, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface};
        if (icon) SDL_SetWindowIcon(window.get(), icon.get());
        else std::cerr << "Window icon unavailable: " << SDL_GetError() << '\n';
    } catch (const std::runtime_error& error) {
        std::cerr << "Window icon unavailable: " << error.what() << '\n';
    }

    LocalInput devices;
    const InputSink dispatch = [&](LocalInputEvent e) { if (input) input(e, *window); };
    RetroPieExit shortcut{retropie};
    layer.OnAttach();
    struct Cleanup {
        Hazel::Layer& layer;
        const std::function<void()>& release;
        ~Cleanup() { release(); layer.OnDetach(); }
    } cleanup{layer, release};
    std::uint64_t previous = SDL_GetPerformanceCounter();
    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT || (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE)) {
                Hazel::WindowCloseEvent close;
                layer.OnEvent(close);
                running = false;
                break;
            }
            if (retropie) shortcut.observe(event, SDL_GetTicks64());
            devices.dispatch(event, dispatch);
            if (quit_requested && quit_requested()) {
                Hazel::WindowCloseEvent close;
                layer.OnEvent(close);
                running = false;
                break;
            }
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                FocusLost lost;
                layer.OnEvent(lost);
            }
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                Hazel::WindowResizeEvent resize(event.window.data1, event.window.data2);
                layer.OnEvent(resize);
            }
        }
        if (!running || (retropie && shortcut.exit_requested(SDL_GetTicks64()))) break;
        if (preferred_size && !is_borderless(*window)) {
            const Size selected = preferred_size();
            if (selected != window_size) {
                window_size = selected;
                SDL_SetWindowSize(window.get(), selected.width, selected.height);
            }
        }
        const std::uint64_t now = SDL_GetPerformanceCounter();
        layer.OnUpdate(static_cast<float>(now - previous) / SDL_GetPerformanceFrequency());
        previous = now;
        Size output{};
        if ((SDL_GetWindowFlags(window.get()) & SDL_WINDOW_MINIMIZED) ||
            SDL_GetRendererOutputSize(renderer.get(), &output.width, &output.height) < 0 ||
            output.width <= 0 || output.height <= 0) {
            SDL_Delay(16);
            continue;
        }
        if (!draw(*renderer, output)) break;
    }
    return 0;
}

}
