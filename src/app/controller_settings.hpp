#pragma once

#include "app/controller_bindings.hpp"
#include "view/controller_settings_view.hpp"

#include <map>

namespace speedball {

struct ControllerSlot {
    std::optional<InputId> input;
    bool vacant{};
};
using ControllerSlots = std::array<ControllerSlot, 4>;
struct ControllerActionEdge { ControllerAction action; bool pressed; };

class ControllerSettings {
public:
    explicit ControllerSettings(std::optional<std::filesystem::path> file);
    // Updates inventory and returns whether this is a fresh physical press.
    bool observe(const LocalInputEvent& event);
    void advance(float seconds);
    void open(int selectable_players = 4);
    void close();
    bool connected(int id) const { return devices_.contains(id); }
    bool is_open() const { return open_; }
    void on_input(const LocalInputEvent& event, const ControllerSlots& slots, bool paused_match, bool fresh_press);
    ControllerSettingsFrame frame(const ControllerSlots& slots, bool paused_match) const;
    std::optional<ControllerActionEdge> gameplay_edge(int player, const LocalInputEvent& event, bool fresh_press);
    void clear_gameplay_edges() { power_held_ = {}; }

private:
    struct Device {
        std::string name;
        std::array<bool, static_cast<int>(PadButton::Count)> held{};
        std::optional<PadButton> last_button;
        float activity_remaining{};
    };
    void persist();

    std::optional<std::filesystem::path> file_;
    ControllerBindings bindings_{};
    std::array<bool, 4> power_held_{};
    std::map<int, Device> devices_;
    std::optional<int> active_device_;
    bool open_{};
    int slot_{}, row_{};
    int selectable_players_{4};
    bool capturing_{};
    std::optional<int> capture_device_;
    std::string_view notice_;
};

}
