#pragma once

#include "app/lobby.hpp"
#include "platform/window.hpp"
#include "view/png_image.hpp"

namespace speedball {

struct TitleFrame { std::filesystem::path filename; Rect atlas_rect; int duration_ms; };
struct TitleAnimation { Size size; std::vector<TitleFrame> frames; int loop_ms; };
TitleAnimation load_title_animation(const std::filesystem::path& root);
PngImage load_title_fallback(const std::filesystem::path& root);
std::size_t title_frame_at(const TitleAnimation& animation, double elapsed_ms);

struct DlcPack;

class TitleScreen {
public:
    TitleScreen(SDL_Renderer& renderer, const std::filesystem::path& root, const DlcPack* pack = nullptr);
    ~TitleScreen();
    void draw(Rect viewport, double elapsed_ms, Mode mode, bool borderless, TitleChoice choice = TitleChoice::Local, std::string_view playing_as = {});

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
