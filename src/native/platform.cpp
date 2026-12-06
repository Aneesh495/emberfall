#include "platform.hpp"

#include <iomanip>
#include <sstream>

namespace ember::native {
namespace {

float axis(SDL_Gamepad* pad, SDL_GamepadAxis key) {
    if (!pad) return 0;
    const float value = static_cast<float>(SDL_GetGamepadAxis(pad,key))/32767.0f;
    return std::copysign(std::max(0.0f,std::abs(value)-0.16f)/0.84f,value);
}

}

Platform::Platform(const char* title, int width, int height, bool audio) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) throw std::runtime_error(SDL_GetError());
    if (audio) SDL_InitSubSystem(SDL_INIT_AUDIO);
    window_ = SDL_CreateWindow(title,width,height,SDL_WINDOW_RESIZABLE | SDL_WINDOW_VULKAN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window_) {
        const std::string error = SDL_GetError();
        SDL_Quit();
        throw std::runtime_error(error);
    }
    SDL_SetWindowMinimumSize(window_,440,340);
    focused_ = (SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

Platform::~Platform() {
    if (pad_) SDL_CloseGamepad(pad_);
    SDL_DestroyWindow(window_);
    SDL_Quit();
}

Input Platform::input(const std::function<void(const SDL_Event&)>& observer) {
    Input input;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (observer) observer(event);
        switch (event.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            input.quit = true;
            break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
            input.resized = true;
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            focused_ = false;
            input.lost_focus = true;
            break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            focused_ = true;
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
            if (!pad_) pad_ = SDL_OpenGamepad(event.gdevice.which);
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (pad_ && SDL_GetGamepadID(pad_) == event.gdevice.which) {
                SDL_CloseGamepad(pad_);
                pad_ = nullptr;
            }
            break;
        case SDL_EVENT_KEY_DOWN:
            if (event.key.repeat || !focused_) break;
            input.select |= event.key.scancode==bindings_[swap];
            input.jump |= event.key.scancode==bindings_[jump];
            input.interact |= event.key.scancode==bindings_[use];
            input.restart |= event.key.scancode==bindings_[restart];
            input.follow |= event.key.scancode==bindings_[follow];
            input.hint |= event.key.scancode==bindings_[hint];
            switch (event.key.scancode) {
            case SDL_SCANCODE_ESCAPE: input.pause = true; break;
            case SDL_SCANCODE_RETURN: input.enter = true; break;
            case SDL_SCANCODE_F9: input.monitor = true; break;
            case SDL_SCANCODE_F11: input.fullscreen = true; break;
            case SDL_SCANCODE_UP: input.up = true; break;
            case SDL_SCANCODE_DOWN: input.down = true; break;
            case SDL_SCANCODE_LEFT: input.left = true; break;
            case SDL_SCANCODE_RIGHT: input.right = true; break;
            default: break;
            }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            if (!focused_ || !pad_ || SDL_GetGamepadID(pad_) != event.gbutton.which) break;
            switch (event.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_SOUTH: input.jump = input.enter = true; break;
            case SDL_GAMEPAD_BUTTON_EAST: input.interact = true; break;
            case SDL_GAMEPAD_BUTTON_NORTH: input.select = true; break;
            case SDL_GAMEPAD_BUTTON_START: input.pause = true; break;
            case SDL_GAMEPAD_BUTTON_BACK: input.hint = true; break;
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: input.follow = true; break;
            case SDL_GAMEPAD_BUTTON_DPAD_UP: input.up = true; break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: input.down = true; break;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT: input.left = true; break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: input.right = true; break;
            default: break;
            }
            break;
        default: break;
        }
    }
    if (!focused_) return input;
    const auto* keys = SDL_GetKeyboardState(nullptr);
    input.movement.x = std::clamp(static_cast<float>(keys[bindings_[right]]) -
                                 static_cast<float>(keys[bindings_[left]])+axis(pad_,SDL_GAMEPAD_AXIS_LEFTX),-1.0f,1.0f);
    input.movement.z = std::clamp(static_cast<float>(keys[bindings_[back]]) -
                                 static_cast<float>(keys[bindings_[forward]])+axis(pad_,SDL_GAMEPAD_AXIS_LEFTY),-1.0f,1.0f);
    input.crouch = keys[bindings_[crouch]] || (pad_ && SDL_GetGamepadButton(pad_,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER));
    return input;
}

void Platform::load_bindings(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) return;
    auto keys = bindings_;
    std::array<bool,action_count> assigned{};
    constexpr std::array<std::string_view,action_count> actions{
        "forward","back","left","right","jump","use","crouch","switch","follow","restart","hint"
    };
    constexpr std::array reserved{SDL_SCANCODE_RETURN,SDL_SCANCODE_ESCAPE,SDL_SCANCODE_F9,
        SDL_SCANCODE_F11,SDL_SCANCODE_UP,SDL_SCANCODE_DOWN,SDL_SCANCODE_LEFT,SDL_SCANCODE_RIGHT};
    std::istringstream file(read_bounded(path,2048));
    std::string row;
    while (std::getline(file,row)) {
        if (row.empty() || row.starts_with('#')) continue;
        std::istringstream entry(row);
        std::string action, key;
        entry >> action >> std::quoted(key);
        if (!entry || (entry >> std::ws, !entry.eof())) throw std::runtime_error("Malformed keyboard binding");
        const auto found = std::ranges::find(actions,action);
        if (found==actions.end()) throw std::runtime_error("Unknown binding action: " + action);
        const auto index = static_cast<std::size_t>(found-actions.begin());
        const auto code = SDL_GetScancodeFromName(key.c_str());
        if (assigned[index] || code==SDL_SCANCODE_UNKNOWN || std::ranges::find(reserved,code)!=reserved.end()) {
            throw std::runtime_error("Unavailable or repeated binding: " + key);
        }
        assigned[index] = true;
        keys[index] = code;
    }
    for (auto key : keys) {
        if (std::ranges::count(keys,key)!=1) throw std::runtime_error("Keyboard actions need distinct keys");
    }
    bindings_ = keys;
}

std::string Platform::binding_summary(bool solo) const {
    const auto name = [&](Action action) { return std::string(SDL_GetScancodeName(bindings_[action])); };
    const auto move = name(forward)+"/"+name(left)+"/"+name(back)+"/"+name(right);
    return move+" MOVE   "+name(jump)+" JUMP   "+name(use)+" USE   "+
           (solo ? name(swap)+" SWITCH   " : "")+name(hint)+" HINT   ESC PAUSE";
}

void Platform::set_fullscreen(bool enabled) const {
    if (!SDL_SetWindowFullscreen(window_,enabled)) throw std::runtime_error(SDL_GetError());
}

std::filesystem::path executable_directory() {
    const char* path = SDL_GetBasePath();
    if (!path) throw std::runtime_error(SDL_GetError());
    return path;
}

std::filesystem::path profile_directory() {
    std::unique_ptr<char,decltype(&SDL_free)> path{SDL_GetPrefPath("Emberfall","The Lantern Reach"),SDL_free};
    if (!path) throw std::runtime_error(SDL_GetError());
    return path.get();
}

}
