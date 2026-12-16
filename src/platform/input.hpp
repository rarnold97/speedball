#pragma once

#include <functional>
#include <memory>
#include <filesystem>
#include <optional>
#include <string>

union SDL_Event;

namespace speedball {

enum class InputKind { Keyboard, Controller };
struct InputId {
    InputKind kind{};
    int instance{};
    bool operator==(const InputId&) const = default;
};
enum class LocalButton { Left, Right, Up, Down, Confirm, Back, Start, Pause, Power, Disconnected,
                         ControllerConnected, ControllerSettings, RosterPage, BioPage, Unmapped };
enum class PadButton { South, East, West, North, LeftShoulder, RightShoulder, LeftStick, RightStick,
                       Back, Guide, Start, DpadLeft, DpadRight, DpadUp, DpadDown,
                       Misc, Paddle1, Paddle2, Paddle3, Paddle4, Touchpad, Count };
struct LocalInputEvent {
    InputId input;
    LocalButton button;
    bool pressed{true};
    std::optional<PadButton> pad_button{};
    std::string device_name{};
};
std::optional<std::filesystem::path> preferences_directory();
using InputSink = std::function<void(LocalInputEvent)>;

class LocalInput {
public:
    LocalInput();
    ~LocalInput();
    void dispatch(const SDL_Event& event, const InputSink& sink);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
