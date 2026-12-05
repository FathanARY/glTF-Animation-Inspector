#pragma once

#include <memory>

#include "compare.h"
#include "viewport.h"

struct GLFWwindow;

namespace inspector {

enum class Side { a, b };

class Desktop {
public:
    bool open(Side side, const std::filesystem::path& file);
    void seek(double time);
    bool scan();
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

    double end_time() const;
    void clear_scan();
    void match_slots();
    void select_matching_clip();
    void jump_to_first();
    std::vector<ViewLayer> view_layers(const Pose* a, const Pose* b) const;
    void frame_camera();
    void draw_viewport(float width, float height, const std::vector<ViewLayer>& layers);
    void draw_slots();
    void draw_slot(Slot& slot, Side side);
    void draw_comparison(const Pose& a, const Pose& b);
    void draw_timeline();

    Viewport viewport_;
    Camera camera_;
    std::unique_ptr<Slot> a_;
    std::unique_ptr<Slot> b_;
    std::vector<JointPair> pairs_;
    std::vector<JointDelta> deltas_;
    std::optional<Difference> first_;
    std::optional<std::size_t> selected_;
    std::string error_;
    std::string match_error_;
    std::string scan_error_;
    double time_ = 0.0;
    bool playing_ = false;
    bool scanned_ = false;
    bool scroll_to_joint_ = false;
    bool show_surface_ = true;
    bool mesh_b_ = false;
    bool skeleton_a_ = true;
    bool skeleton_b_ = true;
};

void style_desktop();

} // namespace inspector
