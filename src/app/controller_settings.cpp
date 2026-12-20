#include "app/controller_settings.hpp"

#include <algorithm>
#include <utility>

namespace speedball {

ControllerSettings::ControllerSettings(std::optional<std::filesystem::path> file)
    : file_(std::move(file)), bindings_(file_ ? load_controller_bindings(*file_) : ControllerBindings{}) {}

bool ControllerSettings::observe(const LocalInputEvent& event)
{
    using enum LocalButton;
    if (event.input.kind != InputKind::Controller) return false;
    const int id = event.input.instance;
    if (event.button == ControllerConnected) {
        devices_.try_emplace(id, Device{event.device_name});
        return false;
    }
    if (event.button == Disconnected) {
        devices_.erase(id);
        if (active_device_ == id) active_device_.reset();
        if (capturing_ && capture_device_ == id) {
            capturing_ = false;
            capture_device_.reset();
            notice_ = "CONTROLLER DISCONNECTED - REMAP CANCELED";
        }
        return false;
    }
    if (!event.pad_button) return false;
    const auto index = static_cast<std::size_t>(*event.pad_button);
    if (index >= static_cast<std::size_t>(PadButton::Count)) return false;
    const auto device = devices_.find(id);
    if (device == devices_.end()) return false;
    auto& pad = device->second;
    const bool was_held = std::exchange(pad.held[index], event.pressed);
    if (!event.pressed || was_held) return false;
    active_device_ = id;
    pad.last_button = event.pad_button;
    pad.activity_remaining = 1.2f;
    return true;
}

std::optional<ControllerActionEdge> ControllerSettings::gameplay_edge(int player, const LocalInputEvent& event, bool fresh_press)
{
    if (event.input.kind != InputKind::Controller || !event.pad_button) return {};
    const auto& binding = bindings_[player-1];
    if (*event.pad_button == binding.jump && fresh_press) return ControllerActionEdge{ControllerAction::Jump, true};
    if (*event.pad_button != binding.power) return {};
    bool& held = power_held_[player-1];
    if (fresh_press && !std::exchange(held, true)) return ControllerActionEdge{ControllerAction::Power, true};
    if (!event.pressed && std::exchange(held, false)) return ControllerActionEdge{ControllerAction::Power, false};
    return {};
}

void ControllerSettings::advance(float seconds)
{
    for (auto& [id, pad] : devices_)
        pad.activity_remaining = std::max(0.f, pad.activity_remaining - seconds);
}

void ControllerSettings::open(int selectable_players)
{
    selectable_players_ = std::clamp(selectable_players, 1, 4);
    if (slot_ >= selectable_players_) slot_ = 0;
    open_ = true;
    capturing_ = false;
    capture_device_.reset();
    notice_ = {};
}

void ControllerSettings::close()
{
    open_ = false;
    capturing_ = false;
    capture_device_.reset();
    notice_ = {};
}

void ControllerSettings::persist()
{
    notice_ = file_ && save_controller_bindings(*file_, bindings_)
        ? "BINDINGS SAVED" : "CHANGED FOR THIS SESSION - COULD NOT SAVE";
}

void ControllerSettings::on_input(const LocalInputEvent& event, const ControllerSlots& slots,
                                  bool paused_match, bool fresh_press)
{
    if (!event.pressed || (event.pad_button && !fresh_press)) return;
    using enum LocalButton;
    if (capturing_) {
        if (event.button == Pause || event.button == Start) {
            capturing_ = false;
            capture_device_.reset();
            notice_ = "REMAP CANCELED";
            return;
        }
        if (!event.pad_button || !devices_.contains(event.input.instance)) return;
        if (!capture_device_) {
            capture_device_ = event.input.instance;
            notice_ = {};
            return;
        }
        if (capture_device_ != event.input.instance) return;
        const auto action = row_ == 0 ? ControllerAction::Jump : ControllerAction::Power;
        const auto& binding = bindings_[slot_];
        if (*event.pad_button == (action == ControllerAction::Jump ? binding.power : binding.jump)) {
            notice_ = "BUTTON ALREADY USED BY THE OTHER ACTION";
            return;
        }
        if (!bind_button(bindings_[slot_], action, *event.pad_button)) {
            notice_ = "CHOOSE A FACE BUTTON, BUMPER OR STICK CLICK";
            return;
        }
        capturing_ = false;
        capture_device_.reset();
        persist();
        return;
    }
    switch (event.button) {
    case Back: case Pause: case Start: case ControllerSettings:
        open_ = false;
        break;
    case Left: case Right:
        slot_ = (slot_ + (event.button == Left ? selectable_players_ - 1 : 1)) % selectable_players_;
        notice_ = {};
        break;
    case Up: case Down:
        row_ = (row_ + (event.button == Up ? 2 : 1)) % 3;
        notice_ = {};
        break;
    case Confirm: {
        if (row_ == 2) {
            bindings_[slot_] = {};
            persist();
            break;
        }
        const auto& selected = slots[slot_];
        if (paused_match) {
            if (selected.vacant || !selected.input) {
                notice_ = "NO CONTROLLER ASSIGNED TO THIS SLOT";
                break;
            }
            if (selected.input->kind == InputKind::Keyboard) {
                notice_ = "THIS SLOT USES A KEYBOARD";
                break;
            }
            if (!devices_.contains(selected.input->instance)) {
                notice_ = "SLOT CONTROLLER NOT DETECTED";
                break;
            }
            capture_device_ = selected.input->instance;
        } else if (devices_.empty()) {
            notice_ = "CONNECT A CONTROLLER FIRST";
            break;
        }
        capturing_ = true;
        notice_ = {};
        break;
    }
    default: break;
    }
}

ControllerSettingsFrame ControllerSettings::frame(const ControllerSlots& slots, bool paused_match) const
{
    ControllerSettingsFrame result{};
    result.player = slot_ + 1;
    result.active_device = active_device_;
    result.row = row_;
    result.capturing = capturing_;
    result.binding_labels = {pad_button_label(bindings_[slot_].jump), pad_button_label(bindings_[slot_].power)};
    const auto& selected = slots[slot_];
    result.slot_status = selected.vacant ? "DISCONNECTED" : !selected.input ? "NOT JOINED" :
        selected.input->kind == InputKind::Keyboard ? "KEYBOARD" :
        devices_.contains(selected.input->instance) ? "CONTROLLER CONNECTED" : "CONTROLLER NOT DETECTED";
    if (!notice_.empty()) result.hint = notice_;
    else if (capturing_) result.hint = capture_device_ ? "PRESS NEW BUTTON ON THE CHOSEN CONTROLLER" : "PRESS A BUTTON TO IDENTIFY A CONTROLLER";
    else result.hint = "LEFT / RIGHT: SLOT   UP / DOWN: ACTION   CONFIRM: EDIT";
    if (!paused_match && !selected.input) result.slot_status = "EDITING SAVED SLOT";

    for (const auto& [id, device] : devices_) {
        int player = 0;
        for (int i = 0; i < static_cast<int>(slots.size()); ++i)
            if (!slots[i].vacant && slots[i].input == InputId{InputKind::Controller, id}) player = i+1;
        const auto activity = device.last_button && device.activity_remaining > 0
            ? pad_button_label(*device.last_button) : std::string_view{};
        result.devices.push_back({id, device.name, player, activity});
    }
    return result;
}

}
