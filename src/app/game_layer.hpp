#pragma once

#include "Hazel/Core/Layer.h"
#include "match/match_clock.hpp"
#include "view/arena_view.hpp"
#include "app/double_tap.hpp"
#include "app/rival_team.hpp"
#include "app/goal_quips.hpp"
#include "app/controller_settings.hpp"
#include "audio/cues.hpp"
#include <functional>
#include <span>
#include "view/setup_view.hpp"

namespace speedball {

using AudioSink = std::function<void(Music, std::span<const Sound>)>;

bool record_winner(ProfileBook& book, const Lineup& lineup, const Match& match, std::optional<Side> solo_ai_side);

class GameLayer final : public Hazel::Layer {
public:
    explicit GameLayer(AudioSink audio = {}, AspectRatio aspect = AspectRatio::FourByThree,
                       std::optional<std::filesystem::path> preferences_dir = {}, const DlcPack* pack = nullptr);
    void OnEvent(Hazel::Event& event) override;
    void OnUpdate(Hazel::Timestep elapsed) override;
    ArenaFrame frame() const;
    std::optional<SetupFrame> setup_frame() const;
    std::optional<ControllerSettingsFrame> controller_settings_frame() const;
    void on_input(LocalInputEvent event, const std::function<void()>& toggle_display = {});
    bool quit_requested() const { return quit_requested_; }
    AspectRatio aspect_ratio() const { return aspect_; }
    int fullscreen_width_percent() const { return fullscreen_width_; }
    double title_elapsed_ms() const { return title_elapsed_ms_; }

private:
    void apply_title_profile(InputId input);
    bool handle_profiles(const LocalInputEvent& event);
    void start_match();
    void return_to_title();
    void clear_inputs();
    bool consume_cpu_input(const LocalInputEvent& event, bool fresh_press);
    ControllerSlots controller_slots() const;
    AudioSink audio_;
    AspectRatio aspect_;
    std::optional<std::filesystem::path> display_file_;
    int fullscreen_width_;
    ControllerSettings controller_settings_;
    const DlcPack* pack_;
    LobbyState lobby_;
    ProfileBook profiles_;
    std::string profile_notice_;
    std::optional<ProfilePanel> profile_panel_;
    std::optional<InputId> profile_owner_;
    std::optional<std::pair<InputId, ProfileId>> title_profile_;
    bool confirming_exit_{};
    bool quit_requested_{};
    double title_elapsed_ms_{};
    std::optional<Lineup> lineup_, pending_;
    float reveal_remaining_{};
    double kickoff_remaining_{};
    bool skip_solo_start_delta_{};
    std::array<bool, 4> vacant_{};
    std::array<std::optional<LocalInputEvent>, 2> claim_held_{};
    Match match_{};
    Roster roster_{Character::Layne, Character::Scott, Character::Kurt, Character::Chris};
    std::mt19937 quote_rng_{std::random_device{}()};
    std::optional<GoalQuote> quote_;
    GoalQuips quips_;
    MatchClock clock_;
    std::optional<RivalTeam> rivals_;
    std::array<bool, 4> cpu_seats_{};
    std::array<std::array<bool, 2>, 4> direction_{};
    std::array<bool, 4> down_held_{};
    std::array<float, 4> crouch_progress_{}, slide_remaining_{};
    std::array<bool, 4> jumps_{};
    std::array<bool, 4> dives_{};
    std::array<int, 4> dashes_{};
    std::array<std::array<DoubleTap, 2>, 4> horizontal_taps_{};
    std::array<DoubleTap, 4> down_taps_{};
    std::array<std::vector<PowerEdge>, 4> power_edges_;
    float animation_time_{};
};

}
