#pragma once

#include <memory>

#include "viewport.h"

struct GLFWwindow;

namespace inspector {

class Desktop {
public:
    bool open(const std::filesystem::path& file);
    void draw(GLFWwindow* window, double elapsed);

private:
    struct Slot {
        explicit Slot(const std::filesystem::path& file);
        const Clip& clip() const { return asset.clips[clip_index]; }

        std::string filename;
        Asset asset;
        Textures textures;
        std::size_t clip_index = 0;
    };

    void frame_camera();
    void draw_viewport(float width, float height);
    void draw_asset_details(float height);
    void draw_timeline();

    Viewport viewport_;
    Camera camera_;
    std::unique_ptr<Slot> slot_;
    std::string error_;
    double time_ = 0.0;
    bool playing_ = false;
    bool show_surface_ = true;
    bool show_skeleton_ = true;
};

void style_desktop();

} // namespace inspector
