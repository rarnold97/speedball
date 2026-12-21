#include "view/arena_view.hpp"
#include "app/dlc_pack.hpp"
#include "view/sprites.hpp"
#include "view/setup_view.hpp"
#include "view/pixel_text.hpp"
#include "match/arena.hpp"

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <cmath>
#include <cstring>
#include <numbers>
#include <stdexcept>
#include <string_view>
#include <algorithm>
#include <utility>
#include <vector>

namespace speedball {
namespace {
using Texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;
constexpr SDL_Color purple{191, 84, 255, 255}, green{80, 255, 124, 255}, white{229, 230, 234, 255};
constexpr std::size_t kurt = static_cast<std::size_t>(Character::Kurt);

void draw_layout(SDL_Renderer* r, const arena::Layout& layout, Rect bounds, bool grass)
{
    const auto x = [&](float v){ return bounds.x + static_cast<int>(std::lround(v * bounds.width / arena::width)); };
    const auto y = [&](float v){ return bounds.y + static_cast<int>(std::lround((arena::height-v) * bounds.height / arena::height)); };
    const auto line = [&](float ax,float ay,float bx,float by, SDL_Color color) {
        SDL_SetRenderDrawColor(r,color.r,color.g,color.b,color.a);
        SDL_RenderDrawLine(r,x(ax),y(ay),x(bx),y(by));
    };
    const auto turf = [&](float low,float high,float height) {
        if (grass) for (int i=2; low+i<high; i+=3) line(low+i,height+1,low+i,height+1+i%2,white);
    };
    for (auto edge : {arena::Edge::Left,arena::Edge::Right,arena::Edge::Floor,arena::Edge::Ceiling}) {
        const bool h = arena::horizontal(edge);
        const float plane = arena::boundary(edge);
        const float low = h ? arena::field.left : arena::field.bottom;
        const float high = h ? arena::field.right : arena::field.top;
        std::vector<std::pair<float,float>> holes;
        for (const auto& lane : layout.warps) if (lane.floor_ceiling == h) holes.emplace_back(lane.low,lane.high);
        for (const auto& goal : layout.goals)
            if (goal.edge == edge && goal.plane == plane) holes.emplace_back(goal.low,goal.high);
        for (const auto& c : layout.corners) {
            if (h && c.cy+c.radius*c.sy == plane) {
                const float end = c.cx+c.radius*c.sx;
                holes.emplace_back(std::min(c.cx,end),std::max(c.cx,end));
            } else if (!h && c.cx+c.radius*c.sx == plane) {
                const float end = c.cy+c.radius*c.sy;
                holes.emplace_back(std::min(c.cy,end),std::max(c.cy,end));
            }
        }
        std::ranges::sort(holes);
        const auto wall = [&](float a,float b) {
            if (a >= b) return;
            if (h) line(a,plane,b,plane,white); else line(plane,a,plane,b,white);
            if (edge == arena::Edge::Floor) turf(a,b,plane);
        };
        float cursor = low;
        for (auto [a,b] : holes) { wall(cursor,a); cursor = std::max(cursor,b); }
        wall(cursor,high);
    }
    for (const auto& c : layout.corners) {
        float px = c.cx+c.radius*c.sx, py = c.cy;
        for (int i=1;i<=12;++i) {
            const float angle = i*std::numbers::pi_v<float>/24;
            const float nx = c.cx+c.radius*c.sx*std::cos(angle), ny = c.cy+c.radius*c.sy*std::sin(angle);
            line(px,py,nx,ny,white);
            px=nx; py=ny;
        }
    }
    for (const auto& b : layout.solids) {
        SDL_SetRenderDrawColor(r,white.r,white.g,white.b,white.a);
        SDL_Rect rect{x(b.left), y(b.top), std::max(1,x(b.right)-x(b.left)),std::max(1,y(b.bottom)-y(b.top))};
        SDL_RenderDrawRect(r,&rect);
        if (b.right-b.left > b.top-b.bottom) turf(b.left,b.right,b.top);
    }
    for (const auto& g : layout.goals) {
        const auto color = g.green ? green : purple;
        for (int i=0;i<2;++i) {
            const float plane = g.plane + (g.edge == arena::Edge::Right || g.edge == arena::Edge::Ceiling ? -i : i);
            if (arena::horizontal(g.edge)) line(g.low,plane,g.high,plane,color);
            else line(plane,g.low,plane,g.high,color);
        }
    }
}

}

struct ArenaView::Impl {
    SDL_Renderer& renderer;
    PixelFont font;
    std::vector<SpriteSheet> sheets;
    std::vector<Texture> sprites;
    std::vector<CompanionSheet> companions;
    std::vector<Texture> companion_sprites;
    std::array<Texture, 2> kurt_gameplay{{{nullptr, SDL_DestroyTexture}, {nullptr, SDL_DestroyTexture}}};
    Texture smoke{nullptr, SDL_DestroyTexture};
    Texture jump_circle{nullptr, SDL_DestroyTexture};
    Texture dot{nullptr, SDL_DestroyTexture};

    explicit Impl(SDL_Renderer& r) : renderer(r), font(r) {}

    Texture texture(int w, int h, const void* rgba)
    {
        Texture t{SDL_CreateTexture(&renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h), SDL_DestroyTexture};
        if (!t || SDL_UpdateTexture(t.get(), nullptr, rgba, w * 4) < 0 ||
            SDL_SetTextureBlendMode(t.get(), SDL_BLENDMODE_BLEND) < 0 ||
            SDL_SetTextureScaleMode(t.get(), SDL_ScaleModeNearest) < 0)
            throw std::runtime_error(SDL_GetError());
        return t;
    }

    // One reusable high-DPI cell per player, rather than four times the GPU
    // memory for every movement and crouch sheet.
    struct DetailCell {
        Texture image{nullptr, SDL_DestroyTexture};
        const std::uint8_t* source{};
        Rect frame{};
    };
    std::array<DetailCell, 4> detail{};
    std::vector<std::uint32_t> expanded;

    SDL_Texture* detail_sprite(int seat, const std::vector<std::uint8_t>& pixels, int width, Rect f)
    {
        auto& cell = detail[seat];
        if (cell.source == pixels.data() && cell.frame == f) return cell.image.get();

        // Scale2x follows diagonal edges with existing palette colors. Clamp
        // reads to this cell so a neighboring animation frame never bleeds in.
        const int stride = f.width * 2;
        expanded.resize(stride * f.height * 2);
        const auto pixel = [&](int x, int y) {
            std::uint32_t value;
            const auto index = (f.y + std::clamp(y, 0, f.height-1)) * width + f.x + std::clamp(x, 0, f.width-1);
            std::memcpy(&value, pixels.data() + index * 4, sizeof(value));
            return value;
        };
        for (int y = 0; y < f.height; ++y) {
            for (int x = 0; x < f.width; ++x) {
                const auto center = pixel(x,y), up = pixel(x,y-1), down = pixel(x,y+1);
                const auto left = pixel(x-1,y), right = pixel(x+1,y);
                const bool corner = up != down && left != right;
                auto* out = expanded.data() + 2 * (y * stride + x);
                out[0] = corner && left == up ? left : center;
                out[1] = corner && up == right ? right : center;
                out[stride] = corner && left == down ? left : center;
                out[stride+1] = corner && down == right ? right : center;
            }
        }
        if (!cell.image) cell.image = texture(stride, f.height * 2, expanded.data());
        else if (SDL_UpdateTexture(cell.image.get(), nullptr, expanded.data(), stride * 4) < 0)
            throw std::runtime_error(SDL_GetError());
        cell.source = pixels.data();
        cell.frame = f;
        return cell.image.get();
    }
};

ArenaView::ArenaView(SDL_Renderer& renderer, const std::filesystem::path& assets, const DlcPack* pack)
    : impl_(std::make_unique<Impl>(renderer))
{
    const auto add_companion = [&](const std::filesystem::path& dir, const std::string& id, const char* facing) {
        auto sheet = load_companion_sheet(dir / (id + "-crouch-" + facing));
        impl_->companion_sprites.push_back(impl_->texture(sheet.width, sheet.height, sheet.rgba.data()));
        impl_->companions.push_back(std::move(sheet));
    };
    for (auto& sheet : load_sheets(assets)) impl_->sheets.push_back(std::move(sheet));
    for (const std::string id : base_sprite_ids)
        for (const char* facing : {"right", "left"})
            add_companion(assets / id / "sheets", id, facing);
    if (pack)
        for (const auto& character : pack->characters) {
            const auto& id = character.id;
            const auto dir = pack->root / "sprites/characters" / id / "sheets";
            for (const char* facing : {"right", "left"}) {
                impl_->sheets.push_back(load_movement_sheet(dir / (id + '-' + facing)));
                add_companion(dir, id, facing);
            }
        }
    for (std::size_t i = 0; i < impl_->sheets.size(); ++i) {
        auto& sheet = impl_->sheets[i];
        impl_->sprites.push_back(impl_->texture(sheet.width, sheet.height, sheet.rgba.data()));
        if (i / 2 == kurt) {
            // Average each 2×2 block so thin lens outlines survive at gameplay resolution.
            // Weight color by alpha so transparent padding doesn't darken the silhouette.
            // Tighten the blended edges without reverting to point sampling or altering the purple palette.
            const auto sharpen_coverage = [](int level) {
                return static_cast<std::uint8_t>(std::clamp(level + (level-128)/2, 0, 255));
            };
            const int width = sheet.width / 2, height = sheet.height / 2;
            std::vector<std::uint8_t> reduced(width * height * 4);
            for (int y = 0; y < height; ++y) {
                for (int x = 0; x < width; ++x) {
                    std::array<int, 3> color{};
                    int alpha = 0;
                    for (int dy = 0; dy < 2; ++dy) {
                        for (int dx = 0; dx < 2; ++dx) {
                            const auto* pixel = &sheet.rgba[((2*y+dy)*sheet.width + 2*x+dx)*4];
                            alpha += pixel[3];
                            for (int c = 0; c < 3; ++c) color[c] += pixel[c]*pixel[3];
                        }
                    }
                    auto* pixel = &reduced[(y*width + x)*4];
                    pixel[3] = sharpen_coverage((alpha + 2) / 4);
                    if (alpha > 0) {
                        const bool neutral = color[0] == color[1] && color[1] == color[2];
                        for (int c = 0; c < 3; ++c) {
                            const int level = (color[c] + alpha/2) / alpha;
                            pixel[c] = neutral ? sharpen_coverage(level) : level;
                        }
                    }
                }
            }
            impl_->kurt_gameplay[i % 2] = impl_->texture(width, height, reduced.data());
        }
    }
    std::array<std::uint8_t, 64 * 64 * 4> smoke{}, jump_circle{}, dot{};
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            const float d = std::hypot((x - 31.5f) / 32, (y - 31.5f) / 32);
            const int i = (y * 64 + x) * 4;
            for (int c = 0; c < 3; ++c) {
                smoke[i + c] = 155;
                dot[i + c] = jump_circle[i + c] = 255;
            }
            const float cloud = 0.55f + 0.22f * std::sin(x * .47f + y * .31f) + .18f * std::cos(y * .72f - x * .24f);
            smoke[i + 3] = static_cast<std::uint8_t>(145 * std::max(0.f, 1 - d) * cloud);
            const float rim = std::clamp(1.f - std::abs(d - .92f)/.06f, 0.f, 1.f);
            const float edge = std::clamp((1.f - d)/.05f, 0.f, 1.f);
            const int grain = (x * 19 ^ y * 31) % 21;
            jump_circle[i + 3] = static_cast<std::uint8_t>(edge * (66 + 32*d + grain + 84*rim));
            dot[i + 3] = d < .92f ? 255 : 0;
        }
    }
    impl_->smoke = impl_->texture(64, 64, smoke.data());
    impl_->jump_circle = impl_->texture(64, 64, jump_circle.data());
    impl_->dot = impl_->texture(64, 64, dot.data());
}

ArenaView::~ArenaView() = default;

std::vector<QuipBubble> layout_quips(const ArenaFrame& frame)
{
    std::vector<QuipBubble> bubbles;
    constexpr int margin = 4;
    for (int seat = 0; seat < frame.seat_count; ++seat) {
        auto remaining = frame.quips[seat];
        if (remaining.empty()) continue;
        const auto& p = frame.seats[seat];
        const int mouth_x = std::clamp(static_cast<int>(p.x) + (p.left ? -5 : 5), margin, arena::width-5);
        const int mouth_y = std::clamp(static_cast<int>(p.y)-21, margin, arena::height-5);
        constexpr std::size_t preferred_columns = 22;
        std::vector<std::string_view> lines;
        std::size_t columns = 0;
        while (!remaining.empty()) {
            auto count = remaining.size();
            if (count > preferred_columns) {
                count = remaining.rfind(' ', preferred_columns);
                if (count == std::string_view::npos || count == 0) count = preferred_columns;
            }
            lines.push_back(remaining.substr(0, count));
            columns = std::max(columns, count);
            remaining.remove_prefix(count);
            if (remaining.starts_with(' ')) remaining.remove_prefix(1);
        }
        const int height = 12 + (static_cast<int>(lines.size())-1)*7;
        const int width = static_cast<int>(columns)*4 + 7;
        const auto place_x = [&](bool left) {
            return std::clamp(left ? mouth_x-width-5 : mouth_x+5, margin, arena::width-width-margin);
        };
        int x = place_x(p.left);
        int y = mouth_y >= height+12 ? mouth_y-height-7 : mouth_y+9;
        // At most one teammate has already spoken. Try the other side, then stack at an edge.
        if (!bubbles.empty()) {
            const auto& a = bubbles.front();
            const auto overlaps_x = [&](int left) { return left < a.x+a.width && a.x < left+width; };
            if (overlaps_x(x) && y < a.y+a.height && a.y < y+height) {
                if (!overlaps_x(place_x(!p.left))) x = place_x(!p.left);
                else {
                    const int above = a.y-height-margin, below = a.y+a.height+margin;
                    y = below+height <= arena::height-margin && (mouth_y >= a.y || above < margin) ? below : above;
                }
            }
        }
        bubbles.push_back({seat, mouth_x, mouth_y, x, y, width, height, std::move(lines)});
    }
    return bubbles;
}

void ArenaView::draw_frame(const ArenaFrame& frame)
{
    auto* r = &impl_->renderer;
    float scale_x, scale_y;
    SDL_RenderGetScale(r, &scale_x, &scale_y);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    const auto fill = [r](SDL_Color c, int x, int y, int w, int h) {
        SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
        const SDL_Rect box{x, y, w, h};
        SDL_RenderFillRect(r, &box);
    };
    const auto effect = [r](SDL_Texture* texture, SDL_Color c, int x, int y, int w, int h) {
        SDL_SetTextureColorMod(texture, c.r, c.g, c.b);
        SDL_SetTextureAlphaMod(texture, c.a);
        const SDL_Rect box{x, y, w, h};
        SDL_RenderCopy(r, texture, nullptr, &box);
    };
    const auto hud_text = [&](int x, int y, std::string_view text, SDL_Color ink) {
        impl_->font.draw(x, y, text, ink);
    };
    constexpr SDL_Color ember{255, 104, 44, 255}, flame_tip{255, 218, 101, 255}, gray{110,110,110,255};
    const auto& layout = arena::layout(frame.map);
    for (const auto& cloud : layout.clouds) {
        const int w = static_cast<int>(cloud.right-cloud.left), h = static_cast<int>(cloud.top-cloud.bottom);
        for (int i=0;i<4;++i)
            effect(impl_->smoke.get(), {255,255,255,170}, static_cast<int>(cloud.left)-w/3+(i%2)*6,
                   arena::height-static_cast<int>(cloud.top)-3+i*h/10, w*3/2,h*9/10);
    }
    draw_layout(r,layout,{0,0,arena::width,arena::height},true);
    for (int team = 0; team < 2; ++team) {
        const int x = team == 0 ? 13 : 301;
        const SDL_Color color = team == 0 ? purple : green;
        fill(white, x, 23, 6, 4);
        fill(white, x + 1, 27, 4, 2);
        fill({0,0,0,255}, x + 1, 24, 1, 1);
        fill({0,0,0,255}, x + 4, 24, 1, 1);
        for (int i = 0; i < 3; ++i)
            fill(i < frame.meters[team] ? color : SDL_Color{59, 59, 59, 255}, x, 32 + 8 * i, 6, 6);
    }
    std::array<int, 2> team_badges{};
    for (int i = 0; i < frame.seat_count; ++i) {
        const auto& p = frame.seats[i];
        if (p.player_number <= 0) continue;
        const int x = p.right_team ? 275 : 25;
        const int y = 30 + 13 * team_badges[p.right_team]++;
        const SDL_Color hot = frame.heat_ready[i] ? ember : gray;
        const SDL_Color rim = frame.heat_ready[i] ? (p.right_team ? green : purple) : gray;
        fill({0,0,0,230}, x-2, y-1, 21, 11);
        constexpr std::array flame{0b0001000, 0b0011000, 0b0011100, 0b0111010, 0b0111110,
                                   0b1111111, 0b1111111, 0b0111110, 0b0011100};
        for (int row = 0; row < 9; ++row)
            for (int col = 0; col < 7; ++col)
                if (flame[row] & (64 >> col)) fill(hot, x+col, y+row, 1, 1);
        if (frame.heat_ready[i]) fill(flame_tip, x+3, y+5, 1, 3);
        const char number[]{'P', static_cast<char>('0' + p.player_number)};
        hud_text(x+9, y+2, std::string_view(number, 2), rim);
    }
    if (std::ranges::any_of(frame.heat_ready, [](bool ready) { return ready; }))
        hud_text(108, 2, "POWER: F / KP0 / PAD X", flame_tip);
    for (const auto& puff : frame.slide_puffs) {
        const float t = std::clamp(puff.progress, 0.f, 1.f);
        const auto alpha = static_cast<Uint8>(180.f * (1.f - t));
        for (int i = 0; i < 3; ++i) {
            const int x = static_cast<int>(puff.x - puff.direction * (2 + i * 2 + t * (6 + i * 2)));
            const int y = static_cast<int>(puff.y - 2 - (4 + i) * t);
            const int size = i == 0 ? 2 : 1;
            fill({215, 195, 164, alpha}, x, y, size, size);
        }
    }
    for (const auto& circle : frame.jump_circles) {
        const float opacity = std::clamp(1.f - circle.age/jump_circle_lifetime, 0.f, 1.f);
        if (opacity == 0) continue;
        const SDL_Color color = circle.right_team ? green : purple;
        constexpr int diameter = jump_orb_diameter;
        effect(impl_->jump_circle.get(), {color.r, color.g, color.b, static_cast<Uint8>(255*opacity)},
               static_cast<int>(circle.x) - diameter/2, static_cast<int>(circle.y) - diameter/2, diameter, diameter);
    }
    for (int i = 0; i < frame.seat_count; ++i) {
        const SeatPose p = frame.seats[i];
        const int x = static_cast<int>(p.x), y = static_cast<int>(p.y);
        const SDL_Color color = p.right_team ? green : purple;
        const bool defending = p.right_team == frame.defending_right;
        if (defending && frame.dissolve >= 1) continue;
        const bool aiming = frame.power_aim && frame.power_aim->seat == i;
        if (aiming || frame.fire_seconds[i] > 0) {
            for (int spark = 0; spark < 11; ++spark) {
                const float age = std::fmod(frame.time * 2.6f + spark * .197f, 1.f);
                const int fx = x + (spark * 7 % 23 - 11);
                const int fy = y-6 - static_cast<int>(age*27);
                const int size = 1 + static_cast<int>((1-age)*4);
                effect(impl_->dot.get(), age < .35f ? flame_tip : ember, fx, fy, size, size+2);
            }
            if (!aiming) {
                const int timer_x = std::clamp(x+12, 5, arena::width-11);
                const int timer_y = std::clamp(y-26, 5, arena::height-11);
                fill({0,0,0,220}, timer_x-2, timer_y-2, 7, 9);
                hud_text(timer_x, timer_y, std::to_string(frame.fire_seconds[i]), flame_tip);
            }
        }
        if (p.airborne && !(defending && frame.dissolve > 0)) {
            for (int j = 7; j >= 0; --j) {
                const int size = 2 + (7-j) / 2;
                effect(impl_->dot.get(), {color.r, color.g, color.b, static_cast<Uint8>(175 - 20*j)},
                       x + (p.left ? 1 : -1) * (j * 3 + 5), y + j * 2 - 15, size, size);
            }
        }
        if (defending && frame.dissolve > .18f) {
            for (int j = 0; j < 28; ++j) {
                const float burst = (frame.dissolve - .18f) / .82f;
                const int dx = static_cast<int>((j % 9 - 4) * (1 + 9 * burst));
                const int dy = static_cast<int>((j % 7 - 3) * (3 + 8 * burst) + 18 * burst * burst);
                fill({255, 45, 65, static_cast<Uint8>(255 * (1-burst))}, x + dx, y - 15 + dy, 1 + j % 3, 2);
            }
            if (frame.dissolve >= .58f) continue;
        }
        const std::size_t sheet_index = p.character * 2 + p.left;
        if (sheet_index >= impl_->sheets.size()) continue;
        const auto& companion = impl_->companions[sheet_index];
        const bool use_companion = p.companion_frame >= 0 &&
            static_cast<std::size_t>(p.companion_frame) < companion.frames.size();
        const auto& movement = impl_->sheets[sheet_index];
        const bool use_kurt_reduction = !use_companion && p.character == kurt && scale_x <= 2 && scale_y <= 2;
        auto* sprite = use_companion ? impl_->companion_sprites[sheet_index].get()
            : use_kurt_reduction ? impl_->kurt_gameplay[p.left].get() : impl_->sprites[sheet_index].get();
        const Rect f = use_companion ? companion.frames[p.companion_frame] : movement.frames[p.frame];
        const int divisor = use_kurt_reduction ? 2 : 1;
        SDL_Rect from{f.x/divisor, f.y/divisor, f.width/divisor, f.height/divisor};
        if (scale_x >= 6 && scale_y >= 6) {
            sprite = use_companion ? impl_->detail_sprite(i, companion.rgba, companion.width, f)
                                   : impl_->detail_sprite(i, movement.rgba, movement.width, f);
            from = {0, 0, f.width*2, f.height*2};
        }
        const int anchor_x = use_companion ? companion.anchor_x : movement.anchor_x;
        const int anchor_y = use_companion ? companion.anchor_y : movement.anchor_y;
        const int sprite_height = !use_companion && p.crouching ? 22 : 32;
        const SDL_Rect to{x-anchor_x/4, y-anchor_y*sprite_height/128, 32, sprite_height};
        const bool dying = defending && frame.dissolve > 0;
        const bool flash = dying && frame.dissolve < .18f && static_cast<int>(frame.dissolve * 28) % 2 == 0;
        SDL_SetTextureColorMod(sprite, 255, dying ? (flash ? 135 : 45) : 255, dying ? (flash ? 145 : 65) : 255);
        SDL_SetTextureAlphaMod(sprite, dying ? static_cast<Uint8>(255 * std::clamp((.58f-frame.dissolve)/.4f, 0.f, 1.f)) : 255);
        SDL_RenderCopy(r, sprite, &from, &to);
        if (p.player_number > 0 && !dying) {
            const int badge_y = std::max(3, y - 34);
            fill({0,0,0,220}, x-5, badge_y-1, 10, 7);
            const char label[]{'P', static_cast<char>('0' + p.player_number)};
            hud_text(x-4, badge_y, std::string_view(label, 2), color);
        }
    }
    const int bx = static_cast<int>(frame.ball_x), by = static_cast<int>(frame.ball_y);
    effect(impl_->dot.get(), white, bx - 4, by - 4, 8, 8);
    effect(impl_->dot.get(), {10,10,12,255}, bx - 3, by - 3, 6, 6);
    if (frame.power_aim) {
        const auto& aim = *frame.power_aim;
        const float ox = std::clamp(frame.ball_x, 4.f, arena::width-5.f);
        const float oy = std::clamp(frame.ball_y, 4.f, arena::height-5.f);
        float length = 25;
        if (aim.dx > 0) length = std::min(length, (arena::width-5.f-ox)/aim.dx);
        else if (aim.dx < 0) length = std::min(length, (4.f-ox)/aim.dx);
        if (aim.dy > 0) length = std::min(length, (arena::height-5.f-oy)/aim.dy);
        else if (aim.dy < 0) length = std::min(length, (4.f-oy)/aim.dy);
        const float tx = ox + length*aim.dx, ty = oy + length*aim.dy;
        const float start = std::min(5.f, length);
        SDL_SetRenderDrawColor(r, flame_tip.r, flame_tip.g, flame_tip.b, 255);
        SDL_RenderDrawLineF(r, ox+start*aim.dx, oy+start*aim.dy, tx, ty);
        const float head = std::min(5.f, length);
        SDL_RenderDrawLineF(r, tx, ty, tx-head*aim.dx-3*aim.dy, ty-head*aim.dy+3*aim.dx);
        SDL_RenderDrawLineF(r, tx, ty, tx-head*aim.dx+3*aim.dy, ty-head*aim.dy-3*aim.dx);
        const auto& p = frame.seats[aim.seat];
        const int x = std::clamp(static_cast<int>(p.x) + (p.left ? 12 : -23), 5, arena::width-17);
        const int y = std::clamp(static_cast<int>(p.y)-25, 5, arena::height-11);
        fill({0,0,0,245}, x-2, y-2, 15, 9);
        hud_text(x, y, std::to_string(aim.seconds_left) + "s", flame_tip);
    }
    const auto bubbles = layout_quips(frame);
    // Draw both tails behind the panels so neither can strike through the other line.
    for (const auto& b : bubbles) {
        const auto& p = frame.seats[b.seat];
        const int direction = p.left ? -1 : 1;
        const int tail_x = std::clamp(b.mouth_x + direction*5, b.x+3, b.x+b.width-4);
        const int tail_y = std::clamp(b.mouth_y, b.y, b.y+b.height-1);
        const SDL_Color team = p.right_team ? green : purple;
        SDL_SetRenderDrawColor(r, team.r, team.g, team.b, 255);
        SDL_RenderDrawLine(r, b.mouth_x, b.mouth_y, tail_x, tail_y);
        SDL_RenderDrawLine(r, b.mouth_x, b.mouth_y, tail_x+direction, tail_y);
    }
    for (const auto& b : bubbles) {
        fill(frame.seats[b.seat].right_team ? green : purple, b.x, b.y, b.width, b.height);
        fill({18,16,22,255}, b.x+1, b.y+1, b.width-2, b.height-2);
        int baseline = b.y+4;
        for (const auto line : b.lines) {
            hud_text(b.x+4, baseline, line, white);
            baseline += 7;
        }
    }
    if (frame.kickoff_countdown) {
        constexpr int scale = 8, panel_width = 48, panel_height = 56;
        fill({0,0,0,225}, (arena::width - panel_width) / 2, (arena::height - panel_height) / 2,
             panel_width, panel_height);
        impl_->font.draw((arena::width - 3 * scale) / 2.f, (arena::height - pixel_text_height * scale) / 2,
                         frame.banner, white, scale, scale);
    } else if (!frame.banner.empty()) {
        const bool blood = frame.banner_drip >= 0;
        const SDL_Color red{255, 53, 72, 255}, drip{156, 13, 31, 255};
        constexpr int rose_size = 11;
        constexpr int quote_columns = 38; // 8 logical pixels per glyph at the compact quote scale.
        const int quote_padding = frame.rose ? 43 : 30;
        constexpr int min_quote_pitch = 14;
        const int max_quote_rows = (arena::height - 8 - quote_padding) / min_quote_pitch;
        std::vector<std::string_view> rows;
        std::string_view remaining = frame.banner;
        while (!remaining.empty()) {
            const auto newline = remaining.find('\n');
            auto line = remaining.substr(0, newline);
            if (frame.death_quote) {
                while (line.size() > quote_columns && rows.size() < static_cast<std::size_t>(max_quote_rows)) {
                    const auto space = line.rfind(' ', quote_columns);
                    const auto end = space == line.npos || space == 0 ? quote_columns : space;
                    rows.push_back(line.substr(0, end));
                    line.remove_prefix(end);
                    line.remove_prefix(std::min(line.find_first_not_of(' '), line.size()));
                }
            }
            if (frame.death_quote && rows.size() >= static_cast<std::size_t>(max_quote_rows)) {
                rows.back() = "...";
                break;
            }
            rows.push_back(line);
            if (newline == remaining.npos) break;
            remaining.remove_prefix(newline + 1);
        }
        const int line_count = static_cast<int>(rows.size());
        const bool long_quote = frame.death_quote && (line_count > 2 ||
            std::ranges::any_of(rows, [](std::string_view row) { return row.size() > 30; }));
        const int pitch = frame.death_quote
            ? std::min(long_quote ? 30 : 31, (arena::height - 8 - quote_padding) / line_count)
            : blood ? 25 : 14;
        const int quote_scale = long_quote ? std::min(4, (pitch - 4) / 5) : 5;
        const int panel_height = frame.death_quote
            ? line_count * pitch + quote_padding
            : blood ? (line_count > 2 ? 94 : 76) : std::max(57, line_count * pitch + 8);
        const int panel_y = (arena::height - panel_height) / 2;
        const int panel_margin = frame.death_quote ? 4 : blood ? 31 : 45;
        fill({0,0,0,225}, panel_margin, panel_y, arena::width - 2 * panel_margin, panel_height);
        int y = panel_y + 7;
        int row_number = 0;
        for (const auto row : rows) {
            const bool dripping_row = blood && (frame.death_quote || row_number < 2);
            const int scale = frame.death_quote ? quote_scale : dripping_row ? 4 : 2;
            const int horizontal_divisor = frame.death_quote ? 2 : 1;
            const float scale_x = static_cast<float>(scale) / horizontal_divisor;
            const int advance = static_cast<int>(pixel_text_advance * scale_x);
            const float width = row.empty() ? 0.f : (row.size()-1)*advance + 3*scale_x;
            const float x = (arena::width - width) / 2;
            if (dripping_row) {
                int letter_x = static_cast<int>(x);
                for (std::size_t i = 0; i < row.size(); ++i, letter_x += advance) {
                    if (row[i] == ' ' || (i + row_number) % 3 != 0) continue;
                    const float delay = static_cast<float>((i * 7) % 5) * .085f;
                    const int length = static_cast<int>(std::max(0.f, frame.banner_drip - delay) * (5 + (i % 4) * 2));
                    if (length > 0) {
                        const int drip_x = letter_x + scale / horizontal_divisor;
                        const int drip_width = 2 / horizontal_divisor;
                        fill(drip, drip_x, y+4*scale, drip_width, length + scale);
                        fill(drip, drip_x-1, y+5*scale+length-2, drip_width + 2, 3);
                    }
                }
            }
            impl_->font.draw(x, y, row, dripping_row ? red : white, scale_x, scale);
            y += blood && !frame.death_quote && row_number >= 2 ? 12 : pitch;
            ++row_number;
        }
        if (frame.rose) {
            constexpr std::array<std::string_view, 11> rose{
                "...RRRR....", "..RrrrrR...", ".RRrRRrRR..", ".RrrRRrrR..", "..RRrrRR...",
                "....GG.....", "....GG..G..", "....GGGG...", "..GGGG.....", "....GG.....", "....G......"};
            const int x = arena::width / 2 - rose_size;
            for (int iy = 0; iy < rose_size; ++iy)
                for (int ix = 0; ix < rose_size; ++ix) {
                    const char pixel = rose[iy][ix];
                    if (pixel != '.')
                        fill(pixel == 'G' ? SDL_Color{50, 184, 88, 255} : pixel == 'R' ? red : drip,
                             x + ix * 2, y + iy * 2, 2, 2);
                }
        }
    }
}

void ArenaView::draw_setup(const SetupFrame& frame)
{
    auto* r = &impl_->renderer;
    constexpr SDL_Color panel{22, 22, 27, 255}, muted{150, 149, 164, 255}, black{0,0,0,255};
    const auto fill = [r](Rect bounds, SDL_Color c) {
        SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
        const SDL_Rect box{bounds.x, bounds.y, bounds.width, bounds.height};
        SDL_RenderFillRect(r, &box);
    };
    const auto text = [&](int x, int y, int scale, std::string_view label, SDL_Color ink) {
        impl_->font.draw(x, y, label, ink, scale, scale);
    };
    if (frame.missing_player > 0) {
        fill({0, 0, 320, 180}, black);
        text(32, 68, 2, "P" + std::to_string(frame.missing_player) + " DISCONNECTED", white);
        text(32, 92, 2, "CONFIRM TO REJOIN", white);
        return;
    }
    if (frame.profiles) {
        fill({0, 0, 320, 180}, panel);
        for (const auto& line : profile_lines(*frame.profiles))
            impl_->font.draw(line.x, line.y, line.text, white, line.scale, line.scale);
        return;
    }
    const bool solo_maps = frame.cpu_setup && frame.cpu_setup->stage == CpuStage::Maps && frame.cpu_setup->mode == Mode::OneVsOne;
    if (frame.voting || solo_maps) {
        text(6,3,2,frame.winner ? "MAP SELECTED" : (solo_maps ? "SELECT A MAP" : "VOTE FOR A MAP"),white);
        for (int i=0;i<arena::map_count;++i) {
            const auto id = static_cast<arena::MapId>(i);
            const auto& layout = arena::layout(id);
            const int x=5+(i%3)*104, y=20+(i/3)*71;
            fill({x,y,101,68},panel);
            fill({x,y,101,1},frame.winner == id || (solo_maps && frame.solo_map == id) ? green : muted);
            text(x+3,y+3,1,layout.name,white);
            draw_layout(r,layout,{x+3,y+9,95,47},false);
            int marker=0;
            for (const auto& vote : frame.votes) if (vote.map == id) {
                const auto color = vote.team == Side::Right ? green : purple;
                const int bx=x+3+marker++*24;
                fill({bx,y+56,21,vote.locked ? 10 : 1},color);
                text(bx+3,y+58,1,"P"+std::to_string(vote.player),vote.locked ? black : color);
            }
        }
        if (frame.winner) text(6,166,2,arena::layout(*frame.winner).name,green);
        else text(6,166,1,solo_maps ? "LEFT / RIGHT: MAP   CONFIRM: PLAY   BACK: RIVAL" : "LEFT / RIGHT: MAP    CONFIRM: LOCK    BACK: UNLOCK",white);
        return;
    }
    if (frame.cpu_setup && frame.cpu_setup->stage == CpuStage::Format) {
        text(8, 10, 2, "PLAY VS CPU", white);
        text(30, 55, 2, frame.mode == Mode::OneVsOne ? "> SOLO <" : "SOLO", frame.mode == Mode::OneVsOne ? green : muted);
        text(30, 80, 2, frame.mode == Mode::TwoVsTwo ? "> CO-OP <" : "CO-OP", frame.mode == Mode::TwoVsTwo ? green : muted);
        text(8, 165, 1, "P1: CHOOSE FORMAT  CONFIRM: NEXT  BACK: TITLE", white);
        return;
    }
    if (frame.cpu_setup && frame.cpu_setup->stage == CpuStage::Rivals) {
        const auto& setup = *frame.cpu_setup;
        text(6, 3, 2, "P1 SELECT RIVAL " + std::to_string(setup.pick + 1), white);
        int selected = 0;
        for (int i = 0; i < static_cast<int>(frame.rivals.size()); ++i) {
            const auto& rival = frame.rivals[i];
            const auto name = static_cast<int>(rival.character) < 4 ? character_names[static_cast<int>(rival.character)] : std::string_view{};
            const std::array<std::string_view, 4> dlc_names{"FRED", "TRENT", "CHESTER", "MAYNARD"};
            const auto label = name.empty() ? dlc_names[static_cast<int>(rival.character)-4] : name;
            if (rival.character == setup.rivals[setup.pick]) selected = i;
            text(8, 20 + i * 11, 1, std::to_string(i+1) + ". " + std::string(label) + " - " + std::string(rival.style), rival.character == setup.rivals[setup.pick] ? green : muted);
        }
        auto habit = frame.rivals[selected].habit;
        int y = 115;
        while (!habit.empty()) {
            auto length = std::min<std::size_t>(habit.size(), 72);
            if (length < habit.size()) { const auto split = habit.rfind(' ', length); if (split != std::string_view::npos && split) length = split; }
            text(8, y, 1, habit.substr(0, length), white);
            habit.remove_prefix(length);
            if (habit.starts_with(' ')) habit.remove_prefix(1);
            y += 8;
        }
        if (setup.pick > 0) {
            for (const auto& rival : frame.rivals) if (rival.character == setup.rivals[0]) {
                const int id = static_cast<int>(rival.character);
                const std::array<std::string_view, 4> dlc_names{"FRED", "TRENT", "CHESTER", "MAYNARD"};
                text(8, 148, 1, "RIVAL 1: " + std::string(id < 4 ? character_names[id] : dlc_names[id-4]), green);
            }
        }
        text(8, 138, 1, frame.seat_status[0], purple);
        text(160, 138, 1, frame.seat_status[1], purple);
        text(8, 165, 1, "P1: MOVE  CONFIRM: SELECT  BACK: PREVIOUS", white);
        return;
    }
    if (frame.has_dlc) {
        text(6, 2, 1, frame.roster_page ? "DLC 2/2" : "BASE 1/2", white);
        text(52, 2, 1, "ROSTER: LEFT / RIGHT", muted);
        text(6, 9, 1, "BIO " + std::to_string(frame.bio_page+1) + "/" + std::to_string(frame.bio_pages) + "   NEXT: T / ] / RB", white);
    } else text(8, 3, 2, "CHOOSE CHARACTER", white);
    text(284, 3, 2, frame.mode == Mode::OneVsOne ? "1v1" : "2v2", muted);
    for (std::size_t i = 0; i < frame.cards.size(); ++i) {
        const auto& card = frame.cards[i];
        fill(card.bounds, panel);
        fill({card.bounds.x, card.bounds.y, card.bounds.width, 1}, muted);
        const auto f = impl_->sheets[card.character*2].frames[0];
        const SDL_Rect src{f.x, f.y, f.width, f.height};
        const auto p = card.portrait;
        const SDL_Rect dst{p.x,p.y,p.width,p.height};
        auto* texture = impl_->sprites[card.character*2].get();
        SDL_SetTextureColorMod(texture, 255, 255, 255);
        SDL_SetTextureAlphaMod(texture, 255);
        SDL_RenderCopy(r, texture, &src, &dst);
        text(card.description_bounds.x, card.bounds.y + 2, card.name.size() > 14 ? 1 : 2, card.name, white);
        constexpr SDL_Color bio_ink{215, 213, 225, 255};
        float y = static_cast<float>(card.description_bounds.y);
        for (const auto line : card.description_lines) {
            impl_->font.draw(card.description_bounds.x, y, line, bio_ink, bio_character_width / pixel_text_advance);
            y += bio_line_pitch;
        }
        for (int j = 0; j < card.badge_count; ++j) {
            const auto& badge = card.badges[j];
            const SDL_Color team = badge.team == Side::Left ? purple : green;
            if (badge.locked) fill(badge.bounds, team);
            else fill({badge.bounds.x, badge.bounds.y, badge.bounds.width, 1}, team);
            text(badge.bounds.x + 3, badge.bounds.y + 2, 1, badge.label, badge.locked ? black : team);
        }
    }
    for (int i = 0; i < 4; ++i)
        text(6 + i % 2 * 157, 162 + i / 2 * 6, 1, frame.seat_status[i], white);
    if (frame.ready && !frame.cpu_setup) text(6, 174, 1, "MAP VOTE: E / RSHIFT / START", green);
    else text(6, 174, 1, frame.cpu_setup ? "CONFIRM: LOCK  BACK: UNLOCK / PREVIOUS" : "WASD SPACE Q E / ARROWS ENTER BKSP RSHIFT / DPAD A B START", muted);
}

}
