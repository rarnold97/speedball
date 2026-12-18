#include "app/benchmark.hpp"
#include "audio/playback.hpp"
#include "view/sprites.hpp"
#include "view/title_screen.hpp"

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>

int main(int argc, char** argv)
{
    try {
        const std::unique_ptr<char, decltype(&SDL_free)> base(SDL_GetBasePath(), SDL_free);
        if (!base) throw std::runtime_error(SDL_GetError());
        const auto assets = std::filesystem::path(base.get()) / "sprites";
        bool timed = false;
        bool retropie = false;
        auto aspect = speedball::AspectRatio::FourByThree;
        for (int i = 1; i < argc; ++i) {
            const std::string_view arg = argv[i];
            if (arg == "--check-assets") {
                speedball::check_window_icon(assets.parent_path() / "icon.png");
                speedball::load_sheets(assets);
                const auto root = assets.parent_path() / "title-screen";
                const auto title = speedball::load_title_animation(root);
                for (const auto& frame : title.frames)
                    speedball::read_png(root / frame.filename, title.size.width, title.size.height);
                speedball::load_title_fallback(root);
                speedball::check_audio_assets(assets.parent_path() / "audio");
                return 0;
            }
            if (arg == "--benchmark-goalmouth") timed = true;
            else if (arg == "--retropie") retropie = true;
            else if (arg == "--aspect=4:3") aspect = speedball::AspectRatio::FourByThree;
            else if (arg == "--aspect=16:9") aspect = speedball::AspectRatio::SixteenByNine;
            else throw std::runtime_error("usage: speedball [--check-assets | --benchmark-goalmouth] [--retropie] [--aspect=4:3 | --aspect=16:9]");
        }
        return speedball::run_benchmark(assets, aspect, timed, retropie);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
