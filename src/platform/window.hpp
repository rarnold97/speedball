#pragma once

#include <cstdint>
#include <unordered_map>
#include <filesystem>
#include <functional>
#include "platform/input.hpp"

struct SDL_Renderer;
struct SDL_Window;

namespace Hazel { class Layer; }

namespace speedball {

struct Size {
    int width;
    int height;
    bool operator==(const Size&) const = default;
};

enum class AspectRatio { FourByThree, SixteenByNine };
#ifdef SPEEDBALL_STEAM_DECK
inline constexpr bool steam_deck_build = true;
#else
inline constexpr bool steam_deck_build = false;
#endif
inline constexpr auto initial_aspect = steam_deck_build ? AspectRatio::SixteenByNine : AspectRatio::FourByThree;

inline constexpr Size window_size_for(AspectRatio ratio)
{
    return ratio == AspectRatio::FourByThree ? Size{640, 480} : Size{960, 540};
}

struct Rect {
    int x{};
    int y{};
    int width{};
    int height{};
    bool operator==(const Rect&) const = default;
};

Rect fit_viewport(Size drawable, Size arena);
inline constexpr int min_fullscreen_width_percent = 70, max_fullscreen_width_percent = 100;
Rect fullscreen_viewport(Size desktop, AspectRatio aspect, Size scene, int width_percent = max_fullscreen_width_percent);
std::uint32_t launch_window_flags(bool retropie);
class RetroPieExit {
public:
    explicit RetroPieExit(bool enabled) : enabled_(enabled) {}
    void observe(const SDL_Event& event, std::uint64_t now);
    bool exit_requested(std::uint64_t now) const;
private:
    struct Hold { bool start{}, back{}; std::uint64_t since{}; };
    std::unordered_map<int, Hold> pads_;
    bool enabled_, keyboard_exit_{};
};
bool is_borderless(SDL_Window& window);
bool toggle_borderless(SDL_Window& window);
using WindowInputSink = std::function<void(LocalInputEvent, SDL_Window&)>;
void check_window_icon(const std::filesystem::path& icon_path);
int run_game(Hazel::Layer& layer, Size window_size, const std::filesystem::path& icon_path,
             const std::function<bool(SDL_Renderer&, Size)>& draw,
             const std::function<void()>& release, const WindowInputSink& input = {},
             const std::function<Size()>& preferred_size = {}, bool retropie = false,
             const std::function<bool()>& quit_requested = {});

}
