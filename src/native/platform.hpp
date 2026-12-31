#pragma once

#include "emberfall/campaign.hpp"
#include "emberfall/renderer.hpp"

#include <SDL3/SDL.h>

#include <functional>

namespace ember::native {

struct Input {
    Vec3 movement;
    bool quit{}, resized{}, pause{}, enter{}, select{}, jump{}, interact{}, crouch{}, fullscreen{};
    bool up{}, down{}, left{}, right{}, lost_focus{}, restart{}, follow{}, monitor{}, hint{};
};

class Platform {
public:
    Platform(const char* title, int width, int height, bool audio);
    ~Platform();
    Platform(const Platform&) = delete;
    Platform& operator=(const Platform&) = delete;
    Input input(const std::function<void(const SDL_Event&)>& observer = {});
    void set_fullscreen(bool enabled) const;
    void load_bindings(const std::filesystem::path& path);
    std::string binding_summary(bool solo) const;
    SDL_Window* window() const { return window_; }
private:
    enum Action { forward, back, left, right, jump, use, crouch, swap, follow, restart, hint, action_count };
    std::array<SDL_Scancode,action_count> bindings_{
        SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_SPACE,
        SDL_SCANCODE_E, SDL_SCANCODE_LCTRL, SDL_SCANCODE_TAB, SDL_SCANCODE_F, SDL_SCANCODE_R, SDL_SCANCODE_H
    };
    SDL_Window* window_{};
    SDL_Gamepad* pad_{};
    bool focused_{true};
};

struct Color {
    float r{},g{},b{},a{1};
};

class Canvas {
public:
    explicit Canvas(float logical_width) : width_(logical_width) {}
    void box(float x,float y,float w,float h,Color c);
    void line(float x0,float y0,float x1,float y1,float thickness,Color c);
    void text(float x,float y,float size,std::string_view content,Color c);
    void wrapped(float x,float y,float size,std::string_view content,Color c,float max_width = 0);
    std::span<const OverlayVertex> vertices() const { return vertices_; }
    float width() const { return width_; }
private:
    float width_;
    std::vector<OverlayVertex> vertices_;
};

std::filesystem::path executable_directory();
std::filesystem::path profile_directory();

}
