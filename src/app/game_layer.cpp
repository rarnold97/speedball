#include "app/game_layer.hpp"
#include "app/display_preferences.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <utility>

namespace speedball {

bool record_winner(ProfileBook& book, const Lineup& lineup, const Match& match, std::optional<Side> solo_ai_side)
{
    if (!match.winner) return true;
    std::vector<Participation> players;
    for (int i = 0; i < match.seat_count; ++i) {
        const auto team = match.teams[i];
        if (lineup.seats[i].cpu || !lineup.seats[i].profile || (solo_ai_side && team == *solo_ai_side)) continue;
        if (solo_ai_side && team == *match.winner) continue;
        players.push_back({*lineup.seats[i].profile, team, lineup.seats[i].character});
    }
    if (players.empty()) return true;
    return book.record(*match.winner, players);
}

GameLayer::GameLayer(AudioSink audio, AspectRatio aspect, std::optional<std::filesystem::path> preferences_dir, const DlcPack* pack)
    : Hazel::Layer("Speedball"), audio_(std::move(audio)), aspect_(aspect),
      display_file_(preferences_dir ? std::optional{*preferences_dir / "fullscreen-width.txt"} : std::nullopt),
      fullscreen_width_(display_file_ ? load_fullscreen_width(*display_file_) : max_fullscreen_width_percent),
      controller_settings_(preferences_dir ? std::optional{*preferences_dir / "controller-bindings.json"} : std::nullopt), pack_(pack),
            profiles_(preferences_dir ? std::optional{*preferences_dir / "profiles.json"} : std::nullopt) {}

void GameLayer::clear_inputs()
{
    direction_ = {};
    down_held_ = {};
    crouch_progress_ = {};
    slide_remaining_ = {};
    jumps_ = {};
    dives_ = {};
    dashes_ = {};
    horizontal_taps_ = {};
    down_taps_ = {};
    power_edges_ = {};
    controller_settings_.clear_gameplay_edges();
    clear_power_taps(match_);
}

void GameLayer::start_match()
{
    match_ = make_match(lineup_->mode, lineup_->map);
    rivals_.reset();
    cpu_seats_ = {};
    for (int i = 0; i < match_.seat_count; ++i) cpu_seats_[i] = lineup_->seats[i].cpu;
    if (std::ranges::any_of(cpu_seats_, [](bool cpu) { return cpu; })) rivals_.emplace(*lineup_);
    vacant_ = {};
    clock_ = {};
    quote_.reset();
    clear_inputs();
    animation_time_ = 0;
    kickoff_remaining_ = 3;
    skip_solo_start_delta_ = false;
    for (int i = 0; i < match_.seat_count; ++i) {
        roster_[i] = lineup_->seats[i].character;
        match_.teams[i] = lineup_->seats[i].team;
        match_.facing_left[i] = match_.teams[i] == Side::Right;
    }
}

void GameLayer::return_to_title()
{
    clear_inputs();
    lineup_.reset();
    rivals_.reset();
    cpu_seats_ = {};
    pending_.reset();
    lobby_ = {};
    profile_panel_.reset();
    profile_owner_.reset();
    title_elapsed_ms_ = 0;
    quips_ = {};
    confirming_exit_ = false;
    claim_held_ = {};
    controller_settings_.close();
}

void GameLayer::OnEvent(Hazel::Event& event)
{
    if (event.GetEventType() != Hazel::EventType::WindowLostFocus) return;
    clear_inputs();
    if (lineup_ && match_.phase != Phase::GameOver) clock_.pause(match_, true);
}

std::optional<SetupFrame> GameLayer::setup_frame() const
{
    if (lineup_) return {};
    auto frame = make_setup_frame(lobby_, pack_);
    frame.profiles = profile_panel_;
    if (title_profile_) if (const auto* profile = profiles_.find(title_profile_->second))
        frame.playing_as = "Playing as: " + profile_name_window(profile->name, 0, std::numeric_limits<std::size_t>::max()).text;
    if (profile_panel_) frame.title = false;
    for (std::size_t i = 0; i < lobby_.seats.size(); ++i) {
        frame.player_labels[i] = "Player " + std::to_string(i + 1);
        const auto id = lobby_.seats[i].profile;
        const auto* profile = id ? profiles_.find(*id) : nullptr;
        if (profile) frame.player_labels[i] = profile_name_window(profile->name, 0, std::numeric_limits<std::size_t>::max()).text;
        if (!lobby_.title && !lobby_.voting && lobby_.seats[i].input) {
            const std::string_view raw_label = profile ? std::string_view(profile->name) : std::string_view(frame.player_labels[i]);
            auto& status = frame.seat_status[i];
            if (!lobby_.seats[i].team && lobby_.seats[i].status.empty())
                status = lobby_.seats[i].cursor_team == Side::Left ? "PURPLE" : "GREEN";
            const std::string hint = lobby_.cpu_setup && lobby_.cpu_setup->stage == CpuStage::Humans && !lobby_.seats[i].locked ? " F/SLASH/X: PROFILE" : !lobby_.seats[i].team ? " UP/DOWN: PROFILE" : "";
            const auto available = 38 - std::min<std::size_t>(37, status.size() + hint.size());
            auto label = profile_name_window(raw_label, 0, available);
            if (label.more) label.text = profile_name_window(raw_label, 0, available - 1).text + ">";
            status = label.text + ":" + status + hint;
            if (status.size() > 39) status.resize(39);
        }
    }
    return frame;
}

ControllerSlots GameLayer::controller_slots() const
{
    ControllerSlots slots{};
    if (lineup_) {
        for (int i = 0; i < match_.seat_count; ++i) {
            const auto& seat = lineup_->seats[i];
            if (seat.cpu) continue;
            slots[seat.player-1] = {seat.input, vacant_[i]};
        }
    } else {
        for (std::size_t i = 0; i < slots.size(); ++i) {
            slots[i].input = lobby_.seats[i].input;
            if (lobby_.cpu_setup && i < 2) slots[i].vacant = lobby_.cpu_setup->vacant[i];
        }
    }
    return slots;
}

std::optional<ControllerSettingsFrame> GameLayer::controller_settings_frame() const
{
    if (!controller_settings_.is_open()) return {};
    return controller_settings_.frame(controller_slots(), lineup_.has_value());
}

void GameLayer::apply_title_profile(InputId input)
{
    if (!title_profile_ || title_profile_->first != input || !profiles_.find(title_profile_->second)) return;
    auto seat = std::ranges::find(lobby_.seats, std::optional{input}, &LobbySeat::input);
    if (seat == lobby_.seats.end()) return;
    if (std::ranges::any_of(lobby_.seats, [&](const LobbySeat& other) {
        return &other != &*seat && other.input && other.profile == title_profile_->second;
    })) return;
    seat->profile = title_profile_->second;
}

bool GameLayer::handle_profiles(const LocalInputEvent& event)
{
    using Button = LocalButton;
    if (lineup_) return false;
    if (event.button == Button::Disconnected) {
        if (profile_owner_ == event.input) { profile_panel_.reset(); profile_owner_.reset(); }
        return false;
    }
    if (!event.pressed) return profile_panel_.has_value();
    if (!profile_panel_) {
        const bool valid_input = event.input.kind != InputKind::Keyboard || (event.input.instance >= 0 && event.input.instance <= 1);
        if (lobby_.title && event.button == Button::Confirm && valid_input &&
            (lobby_.title_choice == TitleChoice::CreateProfile || lobby_.title_choice == TitleChoice::SelectProfile)) {
            profile_owner_ = event.input;
            profile_panel_ = ProfilePanel{};
            auto& panel = *profile_panel_;
            panel.owner = event.input;
            panel.origin = lobby_.title_choice == TitleChoice::CreateProfile ? ProfileOrigin::TitleCreate : ProfileOrigin::TitleSelect;
            panel.page = panel.origin == ProfileOrigin::TitleCreate ? ProfilePage::Create : ProfilePage::Picker;
            panel.rows = profiles_.ranked();
            panel.message = profiles_.available() ? profile_notice_ : "PROFILE STORAGE UNAVAILABLE";
            return true;
        }
        if (lobby_.title && (event.button == Button::Power ||
            (event.button == Button::Confirm && valid_input && lobby_.title_choice == TitleChoice::Leaderboard))) {
            profile_panel_ = ProfilePanel{};
            profile_panel_->page = ProfilePage::Leaderboard;
            profile_panel_->rows = profiles_.ranked();
            profile_panel_->message = profiles_.available() ? profile_notice_ : "PROFILE STORAGE UNAVAILABLE";
            return true;
        }
        const bool cpu_picker = lobby_.cpu_setup && lobby_.cpu_setup->stage == CpuStage::Humans && event.button == Button::Power;
        if (lobby_.title || lobby_.voting || (!cpu_picker && (lobby_.cpu_setup || (event.button != Button::Up && event.button != Button::Down)))) return false;
        const auto seat = std::ranges::find(lobby_.seats, std::optional{event.input}, &LobbySeat::input);
        if (seat == lobby_.seats.end() || (!cpu_picker && seat->team) || (cpu_picker && seat->locked)) return false;
        profile_owner_ = event.input;
        profile_panel_ = ProfilePanel{};
        profile_panel_->player = static_cast<int>(seat - lobby_.seats.begin()) + 1;
        profile_panel_->rows = profiles_.ranked();
        profile_panel_->message = profiles_.available() ? profile_notice_ : "PROFILE STORAGE UNAVAILABLE";
        return true;
    }
    auto& panel = *profile_panel_;
    if (panel.page == ProfilePage::Leaderboard) {
        if (event.button == Button::Back) profile_panel_.reset();
        else if (event.button == Button::Up && panel.cursor > 0) { --panel.cursor; panel.name_offset = 0; }
        else if (event.button == Button::Down && panel.cursor + 1 < panel.rows.size()) { ++panel.cursor; panel.name_offset = 0; }
        else if (event.button == Button::Left && panel.name_offset > 0) --panel.name_offset;
        else if (event.button == Button::Right && !panel.rows.empty()) {
            const auto& row = panel.rows[panel.cursor];
            if (profile_name_window(row.name, panel.name_offset, profile_name_width(row)).more) ++panel.name_offset;
        }
        return true;
    }
    if (profile_owner_ != event.input) return true;
    auto* seat = panel.origin == ProfileOrigin::Seat ? &lobby_.seats[panel.player - 1] : nullptr;
    if (panel.page == ProfilePage::Create) {
        constexpr std::string_view glyphs = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ";
        if (event.button == Button::Left || event.button == Button::Right) {
            auto index = glyphs.find(panel.glyph);
            index = (index + glyphs.size() + (event.button == Button::Right ? 1 : -1)) % glyphs.size();
            panel.glyph = glyphs[index];
        } else if (event.button == Button::Confirm) panel.draft += panel.glyph;
        else if (event.button == Button::Up && !panel.draft.empty()) panel.draft.pop_back();
        else if (event.button == Button::Back) { if (panel.origin == ProfileOrigin::TitleCreate) { profile_panel_.reset(); profile_owner_.reset(); } else { panel.page = ProfilePage::Picker; panel.message.clear(); } }
        else if (event.button == Button::Start) {
            const auto first = panel.draft.find_first_not_of(' ');
            if (first == std::string::npos) panel.message = "NAME REQUIRED";
            else {
                const auto last = panel.draft.find_last_not_of(' ');
                if (auto id = profiles_.create(panel.draft.substr(first, last - first + 1))) {
                    if (seat) seat->profile = *id; else title_profile_ = std::pair{event.input, *id};
                    profile_panel_.reset(); profile_owner_.reset();
                } else panel.message = "COULD NOT SAVE PROFILE";
            }
        }
        return true;
    }
    if (event.button == Button::Back) { profile_panel_.reset(); profile_owner_.reset(); }
    else if (event.button == Button::Up && panel.cursor > 0) { --panel.cursor; panel.name_offset = 0; }
    else if (event.button == Button::Down && panel.cursor + 1 < panel.rows.size() + panel.first_saved()) { ++panel.cursor; panel.name_offset = 0; }
    else if (event.button == Button::Left && panel.name_offset > 0) --panel.name_offset;
    else if (event.button == Button::Right && panel.cursor >= panel.first_saved() && profile_name_window(panel.rows[panel.cursor - panel.first_saved()].name, panel.name_offset, 50).more) ++panel.name_offset;
    else if (event.button == Button::Confirm) {
        if (panel.cursor == panel.first_saved() - 1) { panel.page = ProfilePage::Create; panel.draft.clear(); panel.message.clear(); panel.glyph = 'A'; }
        else {
            const std::optional<ProfileId> id = seat && panel.cursor == 0 ? std::nullopt : std::optional{panel.rows[panel.cursor - panel.first_saved()].id};
            const bool occupied = id && std::ranges::any_of(lobby_.seats, [&](const LobbySeat& other) { return &other != seat && other.input && other.profile == id; });
            if (occupied) panel.message = "PROFILE IN USE";
            else { if (seat) seat->profile = id; else title_profile_ = std::pair{event.input, *id}; profile_panel_.reset(); profile_owner_.reset(); }
        }
    }
    return true;
}

bool GameLayer::consume_cpu_input(const LocalInputEvent& event, bool fresh_press)
{
    using Button = LocalButton;
    for (auto& held : claim_held_) {
        if (held && held->input == event.input &&
            ((held->pad_button && held->pad_button == event.pad_button) ||
             (!held->pad_button && held->button == event.button))) {
            if (!event.pressed) held.reset();
            return true;
        }
    }
    if (!lobby_.cpu_setup) return false;
    auto& setup = *lobby_.cpu_setup;
    const int humans = setup.mode == Mode::OneVsOne ? 1 : 2;
    if (event.button == Button::ControllerConnected) return true;
    int owner = -1;
    for (int i = 0; i < humans; ++i)
        if (!setup.vacant[i] && lobby_.seats[i].input == event.input) owner = i;
    if (event.button == Button::Disconnected) {
        for (auto& held : claim_held_)
            if (held && held->input == event.input) held.reset();
        if (owner >= 0) {
            lobby_.seats[owner].input.reset();
            setup.vacant[owner] = true;
            if (lineup_) {
                for (int i = 0; i < match_.seat_count; ++i)
                    if (!lineup_->seats[i].cpu && lineup_->seats[i].player == owner + 1) vacant_[i] = true;
                if (match_.phase != Phase::GameOver) clock_.pause(match_, true);
            } else if (pending_ || lobby_.winner) {
                pending_.reset();
                lobby_.winner.reset();
                for (auto& seat : lobby_.seats) seat.vote_locked = false;
            }
            if (profile_owner_ == event.input) { profile_panel_.reset(); profile_owner_.reset(); }
            confirming_exit_ = false;
            controller_settings_.close();
            clear_inputs();
        }
        return true;
    }
    int missing = -1;
    for (int i = 0; i < humans; ++i)
        if (setup.vacant[i]) { missing = i; break; }
    const bool valid_id = event.input.instance >= 0 &&
        (event.input.kind == InputKind::Keyboard ? event.input.instance <= 1
                                                 : controller_settings_.connected(event.input.instance));
    if (missing >= 0) {
        if (owner < 0 && valid_id && event.pressed && event.button == Button::Confirm &&
            (!event.pad_button || fresh_press)) {
            lobby_.seats[missing].input = event.input;
            setup.vacant[missing] = false;
            if (lineup_) {
                for (int i = 0; i < match_.seat_count; ++i) {
                    if (!lineup_->seats[i].cpu && lineup_->seats[i].player == missing + 1) {
                        lineup_->seats[i].input = event.input;
                        vacant_[i] = false;
                    }
                }
            }
            claim_held_[missing] = event;
        }
        return true;
    }
    if (event.input.kind == InputKind::Keyboard && event.input.instance == -1 &&
        (event.button == Button::Pause || event.button == Button::ControllerSettings)) {
        return std::none_of(lobby_.seats.begin(), lobby_.seats.begin() + humans,
            [](const LobbySeat& seat) { return seat.input && seat.input->kind == InputKind::Keyboard; });
    }
    if (owner >= 0) return false;
    if (!lineup_ && setup.stage == CpuStage::Humans && humans == 2 &&
        !lobby_.seats[1].input && valid_id && event.button == Button::Confirm &&
        (!event.pad_button || fresh_press)) return false;

    return true;
}

void GameLayer::on_input(LocalInputEvent event, const std::function<void()>& toggle_display)
{
    using Button = LocalButton;
    if (event.button == Button::Disconnected && title_profile_ && title_profile_->first == event.input) title_profile_.reset();
    const bool fresh_press = controller_settings_.observe(event);
    if (consume_cpu_input(event, fresh_press)) return;
    if (controller_settings_.is_open() && event.button != Button::Disconnected) {
        controller_settings_.on_input(event, controller_slots(), lineup_.has_value(), fresh_press);
        if (!controller_settings_.is_open()) clear_inputs();
        return;
    }
    if (!profile_panel_ && !confirming_exit_ && event.button == Button::ControllerSettings && event.pressed && (!event.pad_button || fresh_press) &&
        ((!lineup_ && lobby_.title) || (lineup_ && match_.paused && match_.phase != Phase::GameOver))) {
        clear_inputs();
        const int human_slots = lineup_ && lobby_.cpu_setup
            ? (lobby_.cpu_setup->mode == Mode::OneVsOne ? 1 : 2) : 4;
        controller_settings_.open(human_slots);
        return;
    }
    if (handle_profiles(event)) return;
    if (!lineup_ && lobby_.title && lobby_.title_choice == TitleChoice::Quit &&
        event.pressed && event.button == Button::Confirm &&
        (event.input.kind != InputKind::Keyboard || (event.input.instance >= 0 && event.input.instance <= 1))) {
        quit_requested_ = true;
        return;
    }
    if (!lineup_) {
        if (!event.pressed) return;
        if (lobby_.title && event.button == Button::Back) {
            if (toggle_display) toggle_display();
            return;
        }
        std::optional<MenuAction> action;
        switch (event.button) {
        case Button::Left: action = MenuAction::Left; break;
        case Button::Right: action = MenuAction::Right; break;
        case Button::Up: action = MenuAction::Up; break;
        case Button::Down: action = MenuAction::Down; break;
        case Button::Confirm: action = MenuAction::Confirm; break;
        case Button::Back: action = MenuAction::Back; break;
        case Button::Start: action = MenuAction::Start; break;
        case Button::BioPage: action = MenuAction::BioPage; break;
        case Button::Disconnected: action = MenuAction::Disconnected; break;
        default: break;
        }
        const bool was_title = lobby_.title;
        if (action) {
            const bool had_seat = std::ranges::find(lobby_.seats, std::optional{event.input}, &LobbySeat::input) != lobby_.seats.end();
            if (auto selected = handle_menu(lobby_, event.input, *action, pack_)) {
                if (lobby_.cpu_setup && selected->mode == Mode::OneVsOne) {
                    lineup_ = selected;
                    pending_.reset();
                    start_match();
                    skip_solo_start_delta_ = true;
                    if (audio_) audio_(music_for(false, &match_), {});
                } else {
                    pending_ = selected;
                    reveal_remaining_ = 1.f;
                }
            }
            if (*action == MenuAction::Confirm && !had_seat) apply_title_profile(event.input);
            if (!lobby_.winner) pending_.reset();
        }
        if (!was_title && lobby_.title) { title_elapsed_ms_ = 0; profile_panel_.reset(); profile_owner_.reset(); }
        return;
    }
    const auto& seats = lineup_->seats;
    int seat = -1, vacancy = -1;
    for (int i = 0; i < match_.seat_count; ++i) {
        if (seats[i].cpu) continue;
        if (vacant_[i]) {
            if (vacancy < 0 || seats[i].player < seats[vacancy].player) vacancy = i;
        } else if (seats[i].input == event.input) {
            seat = i;
        }
    }
    if (event.button == Button::Disconnected && seat >= 0) {
        vacant_[seat] = true;
        confirming_exit_ = false;
        clear_inputs();
        if (match_.phase != Phase::GameOver) clock_.pause(match_, true);
        return;
    }
    if (vacancy >= 0 && seat < 0 && event.pressed && event.button == Button::Confirm) {
        lineup_->seats[vacancy].input = event.input;
        lobby_.seats[seats[vacancy].player - 1].input = event.input;
        vacant_[vacancy] = false;
        return;
    }
    if (seat >= 0 && event.pressed && match_.phase == Phase::GameOver) {
        if (event.button == Button::Confirm && vacancy < 0) start_match();
        if (event.button == Button::Back && lobby_.cpu_setup) {
            lineup_.reset();
            rivals_.reset();
            cpu_seats_ = {};
            quips_ = {};
            lobby_.cpu_setup->stage = CpuStage::Maps;
            lobby_.voting = lobby_.cpu_setup->mode == Mode::TwoVsTwo;
            lobby_.winner.reset();
            for (auto& slot : lobby_.seats) slot.vote_locked = false;
            clear_inputs();
            return;
        }
        if (event.button == Button::Back) {
            for (int i = 0; i < match_.seat_count; ++i) {
                auto& slot = lobby_.seats[seats[i].player - 1];
                if (vacant_[i]) slot = {};
                else slot.locked = false;
            }
            lineup_.reset();
            rivals_.reset();
            cpu_seats_ = {};
            quips_ = {};
            lobby_.voting = false;
            lobby_.winner.reset();
            clear_inputs();
        }
        return;
    }
    if (confirming_exit_) {
        if (!event.pressed) return;
        if (seat >= 0 && event.button == Button::Confirm) return_to_title();
        else if (event.button == Button::Pause || (seat >= 0 && (event.button == Button::Back || event.button == Button::Start)))
            confirming_exit_ = false;
        return;
    }
    if (event.pressed && vacancy < 0 && (event.button == Button::Pause || (seat >= 0 && event.button == Button::Start))) {
        if (match_.phase != Phase::GameOver) {
            clear_inputs();
            clock_.pause(match_, !match_.paused);
        }
        return;
    }
    if (seat >= 0 && vacancy < 0 && match_.paused && event.pressed) {
        if (event.button == Button::Back) confirming_exit_ = true;
        if (event.button == Button::Up || event.button == Button::Down) {
            const int width = std::clamp(fullscreen_width_ + (event.button == Button::Up ? 1 : -1),
                                         min_fullscreen_width_percent, max_fullscreen_width_percent);
            if (width != fullscreen_width_) {
                fullscreen_width_ = width;
                if (display_file_ && !save_fullscreen_width(*display_file_, width))
                    std::cerr << "Could not save fullscreen width to " << *display_file_ << '\n';
            }
        }
        if (event.button == Button::Left || event.button == Button::Right)
            aspect_ = aspect_ == AspectRatio::FourByThree ? AspectRatio::SixteenByNine : AspectRatio::FourByThree;
        return;
    }
    if (seat < 0 || match_.paused || match_.phase != Phase::Playing || kickoff_remaining_ > 0) {
        if (seat >= 0 && !event.pressed) {
            if (event.button == Button::Left || event.button == Button::Right)
                direction_[seat][event.button == Button::Right] = false;
            if (event.button == Button::Down) down_held_[seat] = false;
        }
        return;
    }
    bool jump_pressed = event.button == Button::Up && event.input.kind == InputKind::Keyboard && event.pressed;
    switch (event.button) {
    case Button::Left: case Button::Right: {
        const bool right = event.button == Button::Right;
        bool& held = direction_[seat][right];
        if (event.pressed && !held) {
            auto& taps = horizontal_taps_[seat];
            taps[!right] = {};
            if (taps[right].press(DoubleTap::Clock::now())) dashes_[seat] = right ? 1 : -1;
        }
        held = event.pressed;
        break;
    }
    case Button::Power:
        if (event.input.kind == InputKind::Keyboard)
            power_edges_[seat].push_back(event.pressed ? PowerEdge::Press : PowerEdge::Release);
        break;
    case Button::Down: {
        const bool was_down = std::exchange(down_held_[seat], event.pressed);
        if (event.pressed && !was_down) dives_[seat] |= down_taps_[seat].press(DoubleTap::Clock::now());
        break;
    }
    default: break;
    }
    if (const auto edge = controller_settings_.gameplay_edge(seats[seat].player, event, fresh_press)) {
        if (edge->action == ControllerAction::Jump) jump_pressed = true;
        else power_edges_[seat].push_back(edge->pressed ? PowerEdge::Press : PowerEdge::Release);
    }
    if (jump_pressed) {
        if (down_held_[seat]) {
            const int horizontal = direction_[seat][1] - direction_[seat][0];
            dashes_[seat] = horizontal != 0 ? horizontal : (match_.facing_left[seat] ? -1 : 1);
            slide_remaining_[seat] = .15f;
            dives_[seat] = false;
            down_taps_[seat] = {};
        } else {
            jumps_[seat] = true;
        }
    }
}

void GameLayer::OnUpdate(Hazel::Timestep elapsed)
{
    controller_settings_.advance(elapsed.GetSeconds());
    if (!lineup_) {
        if (pending_ && (reveal_remaining_ -= elapsed.GetSeconds()) <= 0) {
            lineup_ = std::exchange(pending_, {});
            start_match();
            if (audio_) audio_(music_for(false, &match_), {});
            return;
        }
        if (lobby_.title) title_elapsed_ms_ += elapsed.GetSeconds() * 1000.0;
        if (audio_) audio_(music_for(lobby_.title, nullptr), {});
        return;
    }
    if (std::exchange(skip_solo_start_delta_, false)) {
        if (audio_) audio_(music_for(false, &match_), {});
        return;
    }
    if (kickoff_remaining_ > 0) {
        if (!match_.paused) kickoff_remaining_ = std::max(0.0, kickoff_remaining_ - elapsed.GetSeconds());
        if (audio_) audio_(music_for(false, &match_), {});
        return;
    }
    std::array<SeatAction, 4> actions{};
    for (std::size_t i = 0; i < direction_.size(); ++i)
        actions[i] = {static_cast<float>(direction_[i][1] - direction_[i][0]), std::exchange(jumps_[i], false),
                      std::exchange(dives_[i], false), std::exchange(dashes_[i], 0), std::exchange(power_edges_[i], {})};
    const bool animate = !match_.paused && match_.phase != Phase::GameOver;
    if (animate && match_.phase == Phase::Playing) {
        const float dt = std::clamp(elapsed.GetSeconds(), 0.f, static_cast<float>(8 * tick_seconds));
        animation_time_ += dt;
        for (int i = 0; i < match_.seat_count; ++i) {
            const bool crouching = down_held_[i] && match_.players[i].grounded;
            crouch_progress_[i] = std::clamp(crouch_progress_[i] + (crouching ? dt : -dt), 0.f, .12f);
            slide_remaining_[i] = std::max(0.f, slide_remaining_[i] - dt);
        }
    }
    std::vector<Sound> sounds;
    const bool had_winner = match_.winner.has_value();
    TickSource source{cpu_seats_,
        [this](const Match& match) { return rivals_->decide(visible_pitch(match)); },
        [this](const Match& match, const TickEvents& events) { rivals_->observe(visible_pitch(match), events); }};
    for (const auto& event : clock_.advance(match_, elapsed.GetSeconds(), actions, rivals_ ? &source : nullptr)) {
        if (audio_) {
            if (const auto cue = sound_for(event.kind); cue &&
                (*cue != Sound::Death || std::ranges::find(sounds, Sound::Death) == sounds.end()))
                sounds.push_back(*cue);
        }
        if (event.kind == EventKind::Kickoff) {
            if (rivals_) rivals_->kickoff();
            quote_.reset();
            clear_inputs();
            kickoff_remaining_ = 3;
        }
        if (event.kind == EventKind::GoalCrossing) {
            // Team quips also include the scorer's teammate. Only the credited seat gets the shout.
            if (audio_ && match_.last_scorer && roster_[*match_.last_scorer] == Character::Fred)
                sounds.push_back(Sound::FredGoal);
            controller_settings_.clear_gameplay_edges();
            down_held_ = {};
            crouch_progress_ = {};
            slide_remaining_ = {};
            down_taps_ = {};
            horizontal_taps_ = {};
            quips_.on_goal(match_, roster_, quote_rng_, pack_);
            quote_ = match_.winner ? std::nullopt : pick_goal_quote(match_, roster_, event.side, quote_rng_, pack_);
        }
    }
    std::optional<Side> cpu_side;
    for (int i = 0; i < match_.seat_count; ++i)
        if (lineup_->seats[i].cpu) { cpu_side = match_.teams[i]; break; }
    if (!had_winner && match_.winner && !record_winner(profiles_, *lineup_, match_, cpu_side))
        profile_notice_ = "COULD NOT SAVE RESULT";
    if (audio_) audio_(music_for(false, &match_), sounds);

}

ArenaFrame GameLayer::frame() const
{
    ArenaFrame result{};
    const Match& previous = clock_.previous ? *clock_.previous : match_;
    const float blend = std::clamp(static_cast<float>(clock_.remainder / tick_seconds), 0.f, 1.f);
    result.map = match_.map;
    result.seat_count = match_.seat_count;
    result.time = animation_time_;
    result.meters = match_.segments;
    result.jump_circles.reserve(match_.jump_orbs.size());
    for (const auto& orb : match_.jump_orbs)
        result.jump_circles.push_back({orb.position.x, arena::height - orb.position.y,
                                     static_cast<float>(orb.age_ticks * tick_seconds), orb.side == Side::Right});
    for (const auto& dust : match_.slide_dust)
        result.slide_puffs.push_back({dust.position.x, arena::height - dust.position.y,
                                     (dust.age_ticks + blend) / slide_dust_lifetime_ticks, dust.direction});
    result.ball_x = std::lerp(previous.ball.position.x, match_.ball.position.x, blend);
    result.ball_y = arena::height - std::lerp(previous.ball.position.y, match_.ball.position.y, blend);
    result.defending_right = match_.defending == Side::Right;
    const bool over = match_.phase == Phase::GameOver;
    const bool dissolving = match_.phase == Phase::Dissolving;
    const bool final_goal = match_.winner.has_value();
    const int death_elapsed = goal_sequence_ticks(final_goal) - match_.dissolve_remaining;
    if (dissolving)
        result.dissolve = std::min(1.f, (death_elapsed + .5f) / death_animation_ticks);
    if (over) result.dissolve = 1;
    int missing = 0;
    for (int i = 0; i < match_.seat_count; ++i)
        if (vacant_[i] && (missing == 0 || lineup_->seats[i].player < missing)) missing = lineup_->seats[i].player;
    if (missing != 0) {
        result.banner = "P" + std::to_string(missing) + " DISCONNECTED\nCONFIRM TO REJOIN";
    } else if (confirming_exit_) {
        result.banner = "LEAVE THIS MATCH?\nMATCH PROGRESS WILL BE LOST\nCONFIRM: MAIN MENU\nBACK: STAY PAUSED";
    } else if (match_.paused) {
        result.banner = aspect_ == AspectRatio::FourByThree ? "PAUSED\nASPECT: < 4:3 >" : "PAUSED\nASPECT: < 16:9 >";
        result.banner += "\nLEFT / RIGHT CHANGE\nFULLSCREEN WIDTH: " + std::to_string(fullscreen_width_) + "%";
        result.banner += "\nUP WIDER / DOWN NARROWER\nESC / START RESUME\nF1 / TOP FACE: CONTROLLERS\nBACK: RETURN TO MAIN MENU";
    } else if (kickoff_remaining_ > 0) {
        result.kickoff_countdown = true;
        result.banner = std::to_string(static_cast<int>(std::ceil(kickoff_remaining_)));
    } else if (over || (dissolving && death_elapsed >= quip_display_ticks)) {
        result.banner_drip = over ? 1.f : static_cast<float>(death_elapsed - quip_display_ticks) / (final_goal ? final_message_ticks : death_message_ticks);
        if (match_.winner) {
            result.banner = "GAME OVER\n";
            int winners = 0;
            for (int i = 0; i < match_.seat_count; ++i) {
                if (match_.teams[i] != *match_.winner) continue;
                if (winners++ > 0) result.banner += " & ";
                result.banner += character_names[static_cast<std::size_t>(roster_[i])];
            }
            result.banner += winners == 1 ? " wins" : " win";
            if (over) result.banner += "\nCONFIRM REMATCH\nBACK TO LOBBY";
        } else if (quote_) {
            result.banner = quote_->text;
            result.death_quote = true;
            result.rose = quote_->rose;
        }
    }
    if (match_.power_aim && result.banner.empty()) {
        const auto& aim = *match_.power_aim;
        const auto direction = power_aim_direction(aim);
        result.power_aim = PowerAimView{aim.seat, direction.x, -direction.y,
                                      (power_aim_ticks - aim.elapsed_ticks + 59) / 60};
    }
    if (result.banner.empty()) result.quips = quips_.visible(match_);
    for (int i = 0; i < match_.seat_count; ++i) {
        result.heat_ready[i] = match_.heat_charges[i] == HeatCharge::Ready;
        result.fire_seconds[i] = (match_.burn_ticks[i] + 59) / 60;
        const Body& player = match_.players[i];
        const Body& before = previous.players[i];
        const bool walking = std::abs(player.velocity.x) > 5;
        const int phase = static_cast<int>(std::fmod(animation_time_, 12.f) * 12);
        const bool crouching = player.grounded && down_held_[i];
        const int pose = crouching ? 0 : player.grounded ? (!before.grounded ? 23 : walking ? 4 + phase % 12 : phase / 3 % 4)
            : player.velocity.y > 50 ? 18 : player.velocity.y > 12 ? 19 : player.velocity.y >= -12 ? 20 : player.velocity.y > -50 ? 21 : 22;
        result.seats[i] = {std::lerp(before.position.x, player.position.x, blend),
                           arena::height - std::lerp(before.position.y, player.position.y, blend) + player.half.y,
                           pose, match_.facing_left[i], match_.teams[i] == Side::Right, !player.grounded,
                           static_cast<std::size_t>(roster_[i]), lineup_->seats[i].player, crouching};
        if (slide_remaining_[i] > 0) {
            const float tick = (.15f - slide_remaining_[i]) / tick_seconds;
            result.seats[i].companion_frame = tick < 2 ? 4 : tick < 4 ? 5 : tick < 7 ? 6 : 7;
        } else if (match_.ground_slides[i].direction) {
            result.seats[i].companion_frame = std::abs(player.velocity.x) >= 55.f ? 6 : 7;
        } else if (player.grounded && (crouching || crouch_progress_[i] > 0)) {
            result.seats[i].companion_frame = std::min(3, static_cast<int>(crouch_progress_[i] / .03f));
        }
    }
    return result;
}

}
