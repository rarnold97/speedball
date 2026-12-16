#include "match/match.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <span>
#include <utility>

namespace speedball {
namespace {

constexpr float slop = .001f;
Vec2 operator+(Vec2 a, Vec2 b) { return {a.x+b.x, a.y+b.y}; }
Vec2 operator-(Vec2 a, Vec2 b) { return {a.x-b.x, a.y-b.y}; }
Vec2 operator*(Vec2 a, float scale) { return {a.x*scale, a.y*scale}; }
float dot(Vec2 a, Vec2 b) { return a.x*b.x + a.y*b.y; }

constexpr int max_momentum_hits = 3;
// Use the visible body for ball hits while keeping the smaller movement collider.
constexpr Vec2 player_ball_half{7.f, 12.f};
constexpr Vec2 player_ball_center{0.f, 5.f};
constexpr float ball_gravity = 224.f;
constexpr int dash_pop_ticks = 9;
constexpr float slide_braking = 300.f;
constexpr int dust_spacing_ticks = 4;
// The four idle sprites are roughly 25 arena units tall, excluding transparent padding.
constexpr float dash_pop_height = 1.5f * 25.f;

enum class Boundary { Solid, SideWall, Portal, Goal, Orb };
struct Hit { float time{2}; Vec2 normal{}; Boundary boundary{}; Side defending{}; std::size_t orb{}; };

constexpr int max_sweeps = 8;
struct BallLeg {
    Vec2 start, end, velocity;
    float from, to;
    BallMomentum momentum;
    bool grounded, straight;
    std::size_t event_count, spent_count;
};
struct OrbTrace {
    const std::vector<JumpOrb>& orbs;
    std::array<BallLeg, max_sweeps> legs;
    std::array<std::size_t, max_sweeps> spent;
    std::size_t leg_count{}, spent_count{};
};

Hit sweep_box(Vec2 start, Vec2 delta, arena::Box b)
{
    const auto slab = [](float p, float d, float low, float high, float& entry, float& exit) {
        if (d == 0) {
            entry = -std::numeric_limits<float>::infinity();
            exit = -entry;
            return p > low && p < high;
        }
        entry = (low - p) / d;
        exit = (high - p) / d;
        if (entry > exit) std::swap(entry, exit);
        return true;
    };
    float nx, fx, ny, fy;
    if (!slab(start.x, delta.x, b.left, b.right, nx, fx) ||
        !slab(start.y, delta.y, b.bottom, b.top, ny, fy)) return {};
    const float enter = std::max(nx, ny);
    if (enter < -slop || enter > 1 || enter >= std::min(fx, fy)) return {};
    return {std::max(0.f, enter), nx > ny ? Vec2{delta.x > 0 ? -1.f : 1.f, 0}
                                         : Vec2{0, delta.y > 0 ? -1.f : 1.f}};
}

// Sweep the outward AABB corner against the playable side of a quarter circle.
Hit sweep_corner(Vec2 p, Vec2 d, Vec2 half, const arena::Corner& c)
{
    const Vec2 q{p.x + c.sx*half.x - c.cx, p.y + c.sy*half.y - c.cy};
    const float a = dot(d,d), b = dot(q,d);
    const float discriminant = b*b - a*(dot(q,q) - c.radius*c.radius);
    if (a == 0 || discriminant < 0) return {};
    const float t = (-b + std::sqrt(discriminant))/a;
    if (t < -slop || t > 1) return {};
    const Vec2 at = q + d*t;
    if (at.x*c.sx < 0 || at.y*c.sy < 0 || dot(at,d) <= 0) return {};
    return {std::max(0.f,t), at*(-1.f/c.radius)};
}

Hit sweep_orb(Vec2 start, Vec2 delta, Vec2 center, float radius)
{
    const Vec2 relative = start - center;
    const float gap = dot(relative, relative) - radius*radius;
    const float inward = dot(relative, delta);
    const float discriminant = inward*inward - dot(delta, delta)*gap;
    if (gap < -slop || inward >= 0 || discriminant <= 0) return {};
    const float time = std::max(0.f, gap) / (-inward + std::sqrt(discriminant));
    if (time > 1) return {};
    const Vec2 normal = relative + delta*time;
    return {time, normal*(1.f/std::hypot(normal.x, normal.y)), Boundary::Orb};
}

bool advance(const arena::Layout& layout, Body& body, float rate, int seat, TickEvents& events,
             std::optional<std::size_t> ignored_solid = {}, BallMomentum* momentum = nullptr,
             bool* straight_shot = nullptr, float* goal_fraction = nullptr, OrbTrace* trace = nullptr)
{
    const bool ball = momentum != nullptr;
    bool wrapped = false;
    body.grounded = false;
    const float duration = tick_seconds * rate;
    float remaining = duration;
    for (int i = 0; i < max_sweeps && remaining > 0; ++i) {
        const Vec2 p = body.position;
        const Vec2 d = body.velocity * remaining;
        Hit hit;
        const auto check_wall = [&](float distance, float travel, Vec2 normal, bool horizontal) {
            if (travel <= 0 || distance > travel) return;
            const float t = std::max(0.f, distance / travel);
            if (t >= hit.time) return;
            const Vec2 edge = p + d*t;
            Boundary boundary = horizontal ? Boundary::Solid : Boundary::SideWall;
            const float offset = horizontal ? edge.x : edge.y;
            const float radius = horizontal ? body.half.x : body.half.y;
            for (const auto& lane : layout.warps)
                if (lane.floor_ceiling == horizontal && offset-radius >= lane.low && offset+radius <= lane.high)
                    boundary = Boundary::Portal;
            hit = {t, normal, boundary};
        };
        check_wall(p.x - body.half.x - arena::field.left, -d.x, {1,0}, false);
        check_wall(arena::field.right - p.x - body.half.x, d.x, {-1,0}, false);
        check_wall(p.y - body.half.y - arena::field.bottom, -d.y, {0,1}, true);
        check_wall(arena::field.top - p.y - body.half.y, d.y, {0,-1}, true);
        if (ball) for (const auto& mouth : layout.goals) {
            using enum arena::Edge;
            const bool horizontal = arena::horizontal(mouth.edge);
            const float sign = mouth.edge == Left || mouth.edge == Floor ? 1.f : -1.f;
            const float travel = -sign * (horizontal ? d.y : d.x);
            const float distance = sign * ((horizontal ? p.y : p.x) - mouth.plane) - (horizontal ? body.half.y : body.half.x);
            if (travel <= 0 || distance < -slop || distance > travel) continue;
            const float t = std::max(0.f, distance / travel);
            const Vec2 at = p + d*t;
            const float offset = horizontal ? at.x : at.y, radius = horizontal ? body.half.x : body.half.y;
            if (t <= hit.time && offset-radius >= mouth.low && offset+radius <= mouth.high)
                hit = {t, {}, Boundary::Goal, mouth.defending_right ? Side::Right : Side::Left};
        }
        for (std::size_t index = 0; index < layout.solids.size(); ++index) {
            if (ignored_solid == index) continue;
            const auto& b = layout.solids[index];
            const auto platform = sweep_box(p, d, {b.left-body.half.x, b.right+body.half.x,
                                                   b.bottom-body.half.y, b.top+body.half.y});
            if (platform.time < hit.time) hit = platform;
        }
        for (const auto& corner : layout.corners) {
            const Hit bank = sweep_corner(p,d,body.half,corner);
            if (bank.time < hit.time) hit = bank;
        }
        if (trace) {
            const auto spent = std::span(trace->spent).first(trace->spent_count);
            for (std::size_t orb = 0; orb < trace->orbs.size(); ++orb) {
                if (std::ranges::find(spent, orb) != spent.end()) continue;
                Hit bounce = sweep_orb(p, d, trace->orbs[orb].position, jump_orb_diameter/2.f + body.half.x);
                if (bounce.time < hit.time) {
                    bounce.orb = orb;
                    hit = bounce;
                }
            }
            const float travel = std::min(1.f, hit.time);
            trace->legs[trace->leg_count++] = {p, p+d*travel, body.velocity, 1-remaining/duration,
                1-remaining*(1-travel)/duration, *momentum, body.grounded, *straight_shot,
                events.size(), trace->spent_count};
        }
        if (hit.time > 1) {
            body.position = p+d;
            break;
        }
        body.position = p + d*hit.time;
        remaining *= 1-hit.time;
        if (hit.boundary == Boundary::Orb) {
            body.position = body.position + hit.normal*slop;
            body.velocity = body.velocity - hit.normal*(2*dot(body.velocity, hit.normal));
            body.grounded = false;
            *straight_shot = false;
            trace->spent[trace->spent_count++] = hit.orb;
            events.push_back({EventKind::OrbDeflection, -1, {}, body.position});
            continue;
        }
        if (hit.boundary == Boundary::Portal) {
            if (hit.normal.x != 0)
                body.position.x = hit.normal.x > 0 ? arena::field.right-body.half.x-slop : arena::field.left+body.half.x+slop;
            else body.position.y = hit.normal.y > 0 ? arena::field.top-body.half.y-slop : arena::field.bottom+body.half.y+slop;
            events.push_back({EventKind::Wrap, seat, {}, body.position});
            wrapped = true;
        } else if (hit.boundary == Boundary::Goal) {
            events.push_back({EventKind::GoalCrossing, seat, hit.defending, body.position});
            if (goal_fraction) *goal_fraction = std::clamp(1.f - remaining / duration, 0.f, 1.f);
            return wrapped;
        } else {
            if (straight_shot) *straight_shot = false;
            body.position = body.position + hit.normal*slop;
            const float normal_speed = dot(body.velocity, hit.normal);
            const bool rests = hit.normal.y > 0 && (!ball || -normal_speed < 22);
            float restitution = rests ? 0 : ball ? .78f : .38f;
            if (momentum && hit.normal.y > 0) {
                *momentum = {};
            } else if (momentum && hit.boundary == Boundary::SideWall &&
                       momentum->hits > 0 && !momentum->wall_bonus_spent) {
                restitution += .07f * momentum->hits;
                momentum->wall_bonus_spent = true;
            }
            body.velocity = body.velocity - hit.normal*((1+restitution)*normal_speed);
            if (ball) {
                const float speed = std::hypot(body.velocity.x, body.velocity.y);
                if (speed > ball_speed_limit) body.velocity = body.velocity * (ball_speed_limit / speed);
            }
            body.grounded = rests;
        }
    }
    return wrapped;
}

float player_rate(const arena::Layout& layout, Vec2 p)
{
    for (const auto& b : layout.clouds)
        if (p.x >= b.left && p.x <= b.right && p.y >= b.bottom && p.y <= b.top) return .25f;
    return 1;
}

Vec2 held_ball_position(const arena::Layout& layout, const Body& ball, const Body& owner, bool left)
{
    const float direction = left ? -1.f : 1.f;
    const Vec2 target{owner.position.x + direction * (player_ball_half.x + ball.half.x + 1.f), owner.position.y};
    if (target.x - ball.half.x <= arena::field.left || target.x + ball.half.x >= arena::field.right ||
        target.y - ball.half.y <= arena::field.bottom || target.y + ball.half.y >= arena::field.top)
        return ball.position;
    for (const auto& p : layout.solids) {
        const arena::Box solid{p.left-ball.half.x, p.right+ball.half.x, p.bottom-ball.half.y, p.top+ball.half.y};
        if ((target.x >= solid.left && target.x <= solid.right && target.y >= solid.bottom && target.y <= solid.top) ||
            sweep_box(ball.position, target-ball.position, solid).time <= 1)
            return ball.position;
    }
    return target;
}

}

Match make_match(Mode mode, arena::MapId map)
{
    Match match{};
    match.map = map;
    const auto& layout = arena::layout(map);
    match.mode = mode;
    match.seat_count = mode == Mode::OneVsOne ? 2 : 4;
    for (int i = 0; i < match.seat_count; ++i) {
        const bool right = i >= match.seat_count / 2;
        const float x = i % (match.seat_count / 2) ? layout.spawn_inner : layout.spawn_outer;
        match.players[i] = {{right ? 320.f-x : x, arena::field.bottom+7}, {}, {5,7}, true};
        match.teams[i] = right ? Side::Right : Side::Left;
        match.facing_left[i] = right;
    }
    constexpr float ball_radius = 4.f;
    match.ball = {{layout.kickoff_x, layout.support_y + ball_radius},
                  {}, {ball_radius, ball_radius}, true};
    return match;
}

void reset_match(Match& match)
{
    match = make_match(match.mode, match.map);
}

void set_paused(Match& match, bool paused)
{
    if (match.paused != paused) clear_power_taps(match);
    match.paused = paused;
}

void clear_power_taps(Match& match)
{
    match.power_taps = {};
}

Vec2 power_aim_direction(const PowerAim& aim)
{
    constexpr int quarter = 30;
    const int t = aim.elapsed_ticks % (4 * quarter);
    const int slope = t < quarter ? t : t < 3 * quarter ? 2 * quarter - t : t - 4 * quarter;
    const float angle = slope * (std::numbers::pi_v<float> / (2 * quarter));
    const float forward = std::max(0.f, std::cos(angle));
    return {aim.left ? -forward : forward, std::sin(angle)};
}

TickEvents step(Match& match, const std::array<SeatAction, 4>& actions)
{
    TickEvents events;
    if (match.paused || match.phase == Phase::GameOver) return events;
    if (match.phase == Phase::Dissolving) {
        if (--match.dissolve_remaining == 0) {
            if (match.winner) {
                match.phase = Phase::GameOver;
            } else {
                const auto segments = match.segments;
                const auto charges = match.heat_charges;
                const auto scorer = match.last_scorer;
                const int consecutive = match.consecutive_goals;
                reset_match(match);
                match.segments = segments;
                match.heat_charges = charges;
                match.last_scorer = scorer;
                match.consecutive_goals = consecutive;
                events.push_back({EventKind::Kickoff});
            }
        }
        return events;
    }
    for (auto& dust : match.slide_dust) ++dust.age_ticks;
    std::erase_if(match.slide_dust, [](const SlideDust& dust) { return dust.age_ticks >= slide_dust_lifetime_ticks; });
    for (auto& orb : match.jump_orbs) ++orb.age_ticks;
    std::erase_if(match.jump_orbs, [](const JumpOrb& orb) { return orb.age_ticks >= jump_orb_lifetime_ticks; });
    const auto& layout = arena::layout(match.map);
    auto& ball = match.ball;
    for (int i = 0; i < match.seat_count; ++i) {
        if (match.burn_ticks[i] > 0) --match.burn_ticks[i];
        if (match.side_dashes[i].remaining_ticks > 0) --match.side_dashes[i].remaining_ticks;
        for (const PowerEdge edge : actions[i].power_edges) {
            const bool aiming = match.power_aim && match.power_aim->seat == i;
            if (edge == PowerEdge::Press) {
                match.power_taps[i] = aiming || match.heat_charges[i] == HeatCharge::Ready;
            } else if (std::exchange(match.power_taps[i], false)) {
                if (aiming) {
                    ball.velocity = power_aim_direction(*match.power_aim) * ball_speed_limit;
                    ball.grounded = false;
                    match.power_aim.reset();
                    match.straight_power_shot = true;
                    match.exempt_shooter = i;
                    match.last_ball_touch = i;
                    events.push_back({EventKind::PowerLaunch, i, {}, ball.position});
                } else if (match.heat_charges[i] == HeatCharge::Ready) {
                    match.heat_charges[i] = HeatCharge::Spent;
                    match.burn_ticks[i] = power_burn_ticks;
                }
            }
        }
    }

    std::array<Vec2, 4> start{};
    std::array<bool, 4> discontinuous{};
    std::array<float, 4> rate{};
    const auto leave_orb = [&](int seat, Vec2 position) {
        match.jump_orbs.push_back({position, match.teams[seat]});
        events.push_back({EventKind::Jump, seat, {}, position});
    };
    for (int i = 0; i < match.seat_count; ++i) {
        Body& p = match.players[i];
        if (match.power_aim && match.power_aim->seat == i) continue;
        const float input = std::clamp(actions[i].horizontal, -1.f, 1.f);
        if (input != 0) match.facing_left[i] = input < 0;
        else if (actions[i].dash != 0) match.facing_left[i] = actions[i].dash < 0;
        const bool grounded = p.grounded;
        const float target = input*86;
        auto& slide = match.ground_slides[i];
        if (!grounded || input * slide.direction < 0 || p.velocity.x * slide.direction <= std::abs(target)) slide = {};
        const float acceleration = (slide.direction ? slide_braking : grounded ? 600.f : 210.f) * tick_seconds;
        if (grounded || std::abs(p.velocity.x) < std::abs(target) || p.velocity.x*input < 0)
            p.velocity.x += std::clamp(target-p.velocity.x, -acceleration, acceleration);
        if (actions[i].dash != 0) {
            const float direction = actions[i].dash < 0 ? -1.f : 1.f;
            const float forward_speed = std::max(0.f, p.velocity.x * direction);
            p.velocity.x = direction * std::min(420.f, forward_speed + 170.f);
            match.side_dashes[i] = {static_cast<int>(direction), dash_pop_ticks};
            slide = {grounded ? static_cast<int>(direction) : 0};
        }
        p.velocity.y -= 310*tick_seconds;
        if (actions[i].dive && !grounded) {
            p.velocity.y = std::max(-480.f, std::min(0.f, p.velocity.y) - 155.f);
            leave_orb(i, p.position);
        } else if (actions[i].jump) {
            p.velocity.x = std::clamp(p.velocity.x + input*27, -480.f, 480.f);
            p.velocity.y = std::min(480.f, std::max(0.f, p.velocity.y) + 103);
            leave_orb(i, p.position);
        } else if (actions[i].dive) {
            for (std::size_t index = 0; index < layout.solids.size(); ++index) {
                const auto& support = layout.solids[index];
                if (support.droppable && std::abs(p.position.y - p.half.y - support.top) <= 2*slop &&
                    p.position.x + p.half.x > support.left && p.position.x - p.half.x < support.right) {
                    match.dropping_through[i] = index;
                    p.velocity.y = std::min(p.velocity.y, -90.f);
                    break;
                }
            }
        }
        start[i] = p.position;
        rate[i] = player_rate(layout, p.position);
        auto& drop = match.dropping_through[i];
        discontinuous[i] = advance(layout, p, rate[i], i, events, drop);
        if (!p.grounded || discontinuous[i] || p.velocity.x * slide.direction <= std::abs(target)) slide = {};
        if (slide.direction && slide.ticks++ % dust_spacing_ticks == 0)
            match.slide_dust.push_back({{p.position.x - slide.direction * p.half.x, p.position.y - p.half.y}, slide.direction});
        if (drop) {
            const auto& ignored = layout.solids[*drop];
            if (p.position.y + p.half.y <= ignored.bottom || p.position.y - p.half.y >= ignored.top ||
                p.position.x + p.half.x <= ignored.left || p.position.x - p.half.x >= ignored.right) drop.reset();
        }
    }

    if (match.power_aim) {
        if (++match.power_aim->elapsed_ticks >= power_aim_ticks) {
            const int owner = match.power_aim->seat;
            match.power_taps[owner] = false;
            match.exempt_shooter = owner;
            match.power_aim.reset();
        }
        return events;
    }

    const bool ball_was_still = std::hypot(ball.velocity.x, ball.velocity.y) < 1.f;
    if (!match.straight_power_shot) {
        if (ball.grounded) ball.velocity.x *= .992f;
        ball.velocity.y -= ball_gravity*tick_seconds;
    }
    const Vec2 ball_start = ball.position;
    float goal_fraction = 1.f;
    OrbTrace trace{match.jump_orbs};
    const bool wrapped_ball = advance(layout, ball, 1, -1, events, {}, &match.ball_momentum,
        &match.straight_power_shot, &goal_fraction, match.jump_orbs.empty() ? nullptr : &trace);
    const bool goal = !events.empty() && events.back().kind == EventKind::GoalCrossing;
    const bool segmented = trace.spent_count != 0;
    // Keep the established contact path for ticks with no orb bounce.
    const BallLeg direct{ball_start, ball.position, ball.velocity, 0, goal_fraction};
    const auto legs = segmented ? std::span<const BallLeg>(trace.legs).first(trace.leg_count)
                                : std::span<const BallLeg>(&direct, 1);
    const auto player_at = [&](int seat, float time) {
        const Vec2 end = match.players[seat].position;
        return (discontinuous[seat] ? end : start[seat] + (end - start[seat])*time) + player_ball_center;
    };
    struct PlayerContact {
        int seat;
        float time, local_time, closing;
        const BallLeg* leg;
        Vec2 face, extent;
        float offset_y;
        bool swept, overlaps;
    };
    struct Catch { int seat; float time, local_time; const BallLeg* leg; };
    std::optional<Catch> catch_contact;
    std::optional<PlayerContact> contact;
    const auto old_contacts = match.ball_contacts;
    const auto exempt = match.exempt_shooter;
    for (int i = 0; i < match.seat_count; ++i) {
        const Body& p = match.players[i];
        const Vec2 extent = player_ball_half + ball.half;
        const auto overlaps = [&](Vec2 position) {
            return std::abs(position.x) <= extent.x && std::abs(position.y) <= extent.y;
        };
        const bool overlaps_end = overlaps(ball.position - player_at(i, goal_fraction));
        if (exempt == i) continue;
        match.ball_contacts[i] = overlaps_end;
        const bool can_catch = match.burn_ticks[i] > 0;
        const bool sweep = !discontinuous[i] && (segmented || !wrapped_ball);
        for (const auto& leg : legs) {
            if (!sweep && &leg != &legs.back()) continue;
            const Vec2 initial = leg.start - player_at(i, leg.from);
            const Vec2 relative = sweep ? leg.end - player_at(i, leg.to) : ball.position - player_at(i, goal_fraction);
            const Hit swept = sweep ? sweep_box(initial, relative-initial, {-extent.x, extent.x, -extent.y, extent.y}) : Hit{};
            const bool swept_hit = swept.time <= 1;
            const bool started_overlapping = sweep && overlaps(initial);
            if (!swept_hit && !started_overlapping && !overlaps(relative)) continue;
            const float local_time = swept_hit ? swept.time : started_overlapping ? 0.f : 1.f;
            const float time = std::lerp(leg.from, leg.to, local_time);
            if (goal && time >= goal_fraction) continue;
            if (can_catch) {
                const float catch_local = started_overlapping ? 0.f : local_time;
                const float at = std::lerp(leg.from, leg.to, catch_local);
                if (!catch_contact || at < catch_contact->time) catch_contact = Catch{i, at, catch_local, &leg};
            }
            if (old_contacts[i]) continue;
            const Vec2 at_hit = sweep ? initial + (relative-initial)*local_time : relative;
            Vec2 face = swept.normal;
            if (!swept_hit) {
                if (std::abs(at_hit.y)/extent.y > std::abs(at_hit.x)/extent.x)
                    face = {0, at_hit.y < 0 ? -1.f : 1.f};
                else
                    face = {at_hit.x < 0 ? -1.f : at_hit.x > 0 ? 1.f : match.teams[i] == Side::Left ? 1.f : -1.f, 0};
            }
            const float closing = dot(p.velocity*rate[i] - leg.velocity, face);
            if (closing <= 0) continue;
            // Keep later impacts eligible for the next tick's new path.
            match.ball_contacts[i] = false;
            if (!contact || time < contact->time || (time == contact->time && closing > contact->closing))
                contact = PlayerContact{i, time, local_time, closing, &leg, face, extent, at_hit.y, swept_hit, overlaps_end};
        }
    }

    const bool caught = catch_contact && (!segmented || !contact || catch_contact->time <= contact->time);
    float actual_time = goal_fraction;
    if (segmented) {
        // The passive sweep is provisional until the earliest player contact is known.
        const BallLeg* stop = caught ? catch_contact->leg : contact ? contact->leg : nullptr;
        if (stop) {
            const float fraction = caught ? catch_contact->local_time : contact->local_time;
            actual_time = std::lerp(stop->from, stop->to, fraction);
            ball.position = stop->start + (stop->end - stop->start)*fraction;
            ball.velocity = stop->velocity;
            ball.grounded = stop->grounded;
            match.ball_momentum = stop->momentum;
            match.straight_power_shot = stop->straight;
            events.resize(stop->event_count);
            trace.spent_count = stop->spent_count;
            match.ball_contacts = old_contacts;
            for (int i = 0; i < match.seat_count; ++i) {
                const Vec2 offset = ball.position - player_at(i, actual_time);
                const Vec2 extent = player_ball_half + ball.half;
                if (std::abs(offset.x) > extent.x || std::abs(offset.y) > extent.y) match.ball_contacts[i] = false;
            }
        }
        auto spent = std::span(trace.spent).first(trace.spent_count);
        std::ranges::sort(spent, std::ranges::greater{});
        for (const auto orb : spent) match.jump_orbs.erase(match.jump_orbs.begin() + orb);
    }
    if (exempt) {
        const Vec2 offset = ball.position - player_at(*exempt, actual_time);
        const Vec2 extent = player_ball_half + ball.half;
        if (std::abs(offset.x) > extent.x || std::abs(offset.y) > extent.y) match.exempt_shooter.reset();
    }
    if (caught) {
        if (goal && !segmented) events.pop_back();
        const int catcher = catch_contact->seat;
        auto& owner = match.players[catcher];
        const bool left = match.facing_left[catcher];
        ball.position = held_ball_position(layout, ball, owner, left);
        ball.velocity = {};
        ball.grounded = false;
        owner.velocity = {};
        match.power_aim = PowerAim{catcher, left};
        match.burn_ticks[catcher] = 0;
        match.power_taps[catcher] = false;
        match.straight_power_shot = false;
        match.exempt_shooter.reset();
        match.ball_momentum = {};
        match.ball_contacts = {};
        match.last_ball_touch = catcher;
        events.push_back({EventKind::PowerCatch, catcher, {}, ball.position});
        return events;
    }

    if (goal && !contact) {
        ball.velocity = {};

        match.defending = events.back().side;
        if (match.last_ball_touch && match.teams[*match.last_ball_touch] != match.defending) {
            const int scorer = *match.last_ball_touch;
            match.consecutive_goals = match.last_scorer == scorer ? match.consecutive_goals + 1 : 1;
            match.last_scorer = scorer;
            if (match.consecutive_goals >= 2 && match.heat_charges[scorer] == HeatCharge::Locked)
                match.heat_charges[scorer] = HeatCharge::Ready;
        } else {
            match.consecutive_goals = 0;
            match.last_scorer.reset();
        }
        match.burn_ticks = {};
        clear_power_taps(match);
        match.straight_power_shot = false;
        match.exempt_shooter.reset();
        const bool right = match.defending == Side::Right;
        if (--match.segments[right] == 0) match.winner = right ? Side::Left : Side::Right;
        match.ground_slides = {};
        match.slide_dust.clear();
        match.phase = Phase::Dissolving;
        match.dissolve_remaining = goal_sequence_ticks(match.winner.has_value());
        for (int i = 0; i < match.seat_count; ++i)
            if (match.teams[i] == match.defending)
                events.push_back({EventKind::Death, i, match.defending, match.players[i].position});
        return events;
    }


    if (contact) {
        const int i = contact->seat;
        const auto& p = match.players[i];
        const auto face = contact->face, extent = contact->extent;
        if (segmented) ball.position = ball.position + face*slop;
        else if (goal) {
            // The player changed the ball's path before it reached the line.
            events.pop_back();
            ball.position = ball_start + (ball.position - ball_start)*contact->local_time + face*slop;
        }
        const float closing = contact->closing;
        match.last_ball_touch = i;
        match.straight_power_shot = false;
        auto& momentum = match.ball_momentum;
        const float incoming_speed = std::hypot(ball.velocity.x, ball.velocity.y);
        const bool builds_momentum = momentum.hits < max_momentum_hits;
        if (builds_momentum) ++momentum.hits;
        const float boost = 1 + .16f * (momentum.hits - 1);
        auto& dash = match.side_dashes[i];
        const bool vertical_pop = ball_was_still && ball.grounded && dash.remaining_ticks > 0 &&
            face.x * dash.direction >= .75f && p.velocity.x * dash.direction > 0;
        if (vertical_pop) {
            // Account for gravity being applied before position integration each tick.
            static const float launch_y = std::sqrt(2*ball_gravity*dash_pop_height) + ball_gravity*tick_seconds/2;
            ball.velocity = {0, launch_y};
            ball.grounded = false;
            dash = {};
            match.exempt_shooter = i;
        } else {
            Vec2 direction = face;
            const float off_waist = std::max(0.f, std::abs(contact->offset_y) - 2.f);
            if (face.x != 0 && off_waist > 0) {
                // Tilt side impacts toward the head or feet as they move away from the waist.
                const float slope = std::copysign(.025f * off_waist*off_waist, contact->offset_y);
                direction = Vec2{face.x, slope} * (1/std::hypot(1.f, slope));
            }
            ball.velocity = ball.velocity + direction*(closing*1.3f*boost);
            if (face.x != 0 && off_waist == 0) ball.velocity.y = 0;
            const float launched_speed = std::hypot(ball.velocity.x, ball.velocity.y);
            // A redirect may otherwise lose speed from the incoming direction.
            const float carried_speed = builds_momentum && momentum.hits > 1 ? incoming_speed + 8.f : 0.f;
            const float target_speed = std::min(ball_speed_limit, std::max(launched_speed, carried_speed));
            if (launched_speed > slop) ball.velocity = ball.velocity * (target_speed / launched_speed);
            if (ball.velocity.y > 0) ball.grounded = false;
            if (!segmented && !goal && contact->swept && contact->overlaps) {
                const auto center = p.position + player_ball_center;
                auto target = ball.position;
                if (face.x != 0) target.x = center.x + face.x*(extent.x+slop);
                else target.y = center.y + face.y*(extent.y+slop);
                target.x = std::clamp(target.x, arena::field.left+ball.half.x, arena::field.right-ball.half.x);
                target.y = std::clamp(target.y, arena::field.bottom+ball.half.y, arena::field.top-ball.half.y);
                // Separation from a player must not put the ball inside a platform or goal divider.
                const Vec2 delta = target - ball.position;
                float travel = 1.f;
                for (const auto& solid : layout.solids) {
                    const auto hit = sweep_box(ball.position, delta, {solid.left-ball.half.x, solid.right+ball.half.x,
                                                                      solid.bottom-ball.half.y, solid.top+ball.half.y});
                    if (hit.time <= travel)
                        travel = std::max(0.f, hit.time - slop/std::hypot(delta.x, delta.y));
                }
                ball.position = ball.position + delta*travel;
            }
        }

        events.push_back({EventKind::Impact, i, {}, ball.position});
        match.ball_contacts[i] = !vertical_pop;
    }
    return events;
}

}
