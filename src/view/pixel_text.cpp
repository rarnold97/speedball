#include "view/pixel_text.hpp"

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <array>
#include <memory>
#include <stdexcept>

namespace speedball {
namespace {
constexpr int glyph_width = 6, glyph_height = 10;
constexpr std::string_view characters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789[]?!'&,.:;/-<>%\x7f";
constexpr int columns = 16;
constexpr int atlas_width = columns*glyph_width;
constexpr int atlas_height = ((characters.size()+columns-1)/columns)*glyph_height;

// Each pair of hex digits encodes one six-pixel row, from top to bottom.
constexpr std::array<std::string_view, characters.size()> glyphs{
    "0c1e3333333f33330000", // A
    "3e3333333e33333e0000",
    "1e3330303030331e0000",
    "3c3633333333363c0000",
    "3f3030303e30303f0000",
    "3f3030303e3030300000",
    "1e3330303733331f0000",
    "333333333f3333330000",
    "1e0c0c0c0c0c0c1e0000",
    "0f0606060636361c0000",
    "33363c383c3633330000",
    "303030303030303f0000",
    "333f3f33333333330000",
    "33333b3f373333330000",
    "1e3333333333331e0000",
    "3e3333333e3030300000",
    "1e33333333333b1e0300",
    "3e3333333e3633330000",
    "1f3030180603033e0000",
    "3f0c0c0c0c0c0c0c0000",
    "333333333333331e0000",
    "33333333331e1e0c0000",
    "33333333333f3f120000",
    "33331e0c0c1e33330000",
    "3333331e0c0c0c0c0000",
    "3f03060c1830303f0000", // Z
    "00001e030f33331f0000", // a
    "30303e333333333e0000",
    "00001e333030331e0000",
    "03031f333333331f0000",
    "00001e333f30331e0000",
    "0e18183c181818180000",
    "00001f333333331f033e",
    "30303e33333333330000",
    "0c000c0c0c0c0c1e0000",
    "0600060606060606361c",
    "303033363c3c36330000",
    "1c0c0c0c0c0c0c1e0000",
    "0000323f3f2b2b2b0000",
    "00003e33333333330000",
    "00001e333333331e0000",
    "00003e333333333e3030",
    "00001f333333331f0303",
    "0000363b303030300000",
    "00001f301c06033e0000",
    "18183e181818180f0000",
    "000033333333331f0000",
    "0000333333331e0c0000",
    "0000333333333f160000",
    "0000331e0c0c1e330000",
    "000033333333331f033e",
    "00003f060c18303f0000", // z
    "1e33373b3333331e0000", // 0
    "0c1c0c0c0c0c0c3f0000",
    "1e3303060c18303f0000",
    "3e0303060e03033e0000",
    "060e1636333f06060000",
    "3f30303e0303033e0000",
    "0e18303e3333331e0000",
    "3f03060c181818180000",
    "1e33331e3333331e0000",
    "1e3333331f03061c0000", // 9
    "1e18181818181818181e", // [
    "1e06060606060606061e", // ]
    "1e3303060c00000c0000", // ?
    "0c0c0c0c0c00000c0000", // !
    "0c0c1800000000000000", // '
    "1c36361c3933331d0000", // &
    "0000000000000c0c1800", // ,
    "0000000000000c0c0000", // .
    "00000c0c00000c0c0000", // :
    "00000c0c00000c0c1800", // semicolon
    "030306060c0c18183030", // /
    "000000003f0000000000", // -
    "0003060c18180c060300", // <
    "0030180c06060c183000", // >
    "31321604080c13132300", // %
    "000000000c0c00000000", // middle dot
};
static_assert([] {
    for (const auto glyph : glyphs) if (glyph.size() != glyph_height*2) return false;
    return true;
}());

constexpr int hex(char digit)
{
    return digit <= '9' ? digit-'0' : digit-'a'+10;
}
}

PixelFont::PixelFont(SDL_Renderer& renderer) : renderer_(renderer), atlas_(nullptr)
{
    std::array<Uint8, atlas_width * atlas_height * 4> rgba{};
    for (std::size_t i = 0; i < glyphs.size(); ++i) {
        const auto glyph = glyphs[i];
        const int x = static_cast<int>(i % columns)*glyph_width;
        const int y = static_cast<int>(i / columns)*glyph_height;
        for (int row = 0; row < glyph_height; ++row) {
            const int bits = hex(glyph[row*2])*16 + hex(glyph[row*2+1]);
            for (int col = 0; col < glyph_width; ++col) {
                const int pixel = ((y+row)*atlas_width + x+col)*4;
                rgba[pixel] = rgba[pixel+1] = rgba[pixel+2] = 255;
                rgba[pixel+3] = bits & (32 >> col) ? 255 : 0;
            }
        }
    }
    const auto destroy = SDL_DestroyTexture;
    std::unique_ptr<SDL_Texture, decltype(destroy)> texture{
        SDL_CreateTexture(&renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, atlas_width, atlas_height), destroy};
    if (!texture || SDL_UpdateTexture(texture.get(), nullptr, rgba.data(), atlas_width*4) < 0 ||
        SDL_SetTextureBlendMode(texture.get(), SDL_BLENDMODE_BLEND) < 0 ||
        SDL_SetTextureScaleMode(texture.get(), SDL_ScaleModeNearest) < 0)
        throw std::runtime_error(SDL_GetError());
    atlas_ = texture.release();
}

PixelFont::~PixelFont()
{
    SDL_DestroyTexture(atlas_);
}

void PixelFont::draw(float x, float y, std::string_view text, SDL_Color ink, float scale_x, float scale_y) const
{
    SDL_SetTextureColorMod(atlas_, ink.r, ink.g, ink.b);
    SDL_SetTextureAlphaMod(atlas_, ink.a);
    for (std::size_t i = 0; i < text.size(); ++i) {
        char ch = text[i];
        if (text.substr(i, 2) == "\xc2\xb7") { ch = '\x7f'; ++i; }
        if (const auto glyph = characters.find(ch); glyph != std::string_view::npos) {
            const SDL_Rect from{static_cast<int>(glyph % columns)*glyph_width,
                                static_cast<int>(glyph / columns)*glyph_height, glyph_width, glyph_height};
            const SDL_FRect to{x, y, 3*scale_x, pixel_text_height*scale_y};
            SDL_RenderCopyF(&renderer_, atlas_, &from, &to);
        }
        x += pixel_text_advance*scale_x;
    }
}

}
