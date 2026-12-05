#include "compare.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {

void check(bool condition, const char* message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

inspector::Asset renumber_nodes(inspector::Asset asset)
{
    const auto remap = [&asset](std::size_t index) { return asset.nodes.size() - 1 - index; };
    std::reverse(asset.nodes.begin(), asset.nodes.end());
    for (auto& node : asset.nodes) {
        if (node.parent != inspector::no_node) {
            node.parent = remap(node.parent);
        }
    }
    for (auto& index : asset.scene_order) {
        index = remap(index);
    }
    for (auto& joint : asset.skin.joints) {
        joint = remap(joint);
    }
    for (auto& primitive : asset.primitives) {
        primitive.node = remap(primitive.node);
    }
    for (auto& clip : asset.clips) {
        for (auto& channel : clip.channels) {
            channel.node = remap(channel.node);
        }
    }
    return asset;
}

void verify(const std::filesystem::path& directory)
{
    using namespace inspector;
    const auto a = load_glb(directory / "A.glb");
    const auto copy = load_glb(directory / "A-copy.glb");
    auto b = load_glb(directory / "B.glb");
    const auto& clip_a = a.clips.front();
    auto& clip_b = b.clips.front();
    const auto pairs = match_joints(a, b);

    check(!first_difference(a, clip_a, copy, copy.clips.front(), match_joints(a, copy)),
          "Identical fixtures must not register differences.");
    const auto result = first_difference(a, clip_a, b, clip_b, pairs);
    check(result && result->time == 1.0 && result->rows.size() == 1 &&
              pairs[result->rows.front()].path == "Root/Hinge",
          "The first difference must be Root/Hinge at exactly 1 s.");

    std::vector<JointDelta> deltas;
    compare_pose(pairs, evaluate_pose(a, clip_a, 1.0), evaluate_pose(b, clip_b, 1.0), deltas);
    const auto hinge = deltas[result->rows.front()];
    check(std::abs(hinge.position_mm - 20.0) < 0.0001 && std::abs(hinge.rotation_degrees - 15.0) < 0.0001,
          "The hinge delta must measure 20 mm and 15 degrees.");
    check(!exceeds_tolerance(deltas.back()), "Tip world movement is inherited and its local delta stays zero.");

    auto same = renumber_nodes(copy);
    for (auto& key : same.clips.front().channels[2].values) {
        key = -key;
    }
    auto& root_motion = same.clips.front().channels.front();
    root_motion.times.insert(root_motion.times.begin() + 1, 0.75);
    root_motion.values.insert(root_motion.values.begin() + 1,
                              glm::mix(root_motion.values.front(), root_motion.values.back(), 0.375));
    check(!first_difference(a, clip_a, same, same.clips.front(), match_joints(a, same)),
          "Renumbering nodes, equivalent quaternion signs and extra aligned keys must preserve pose equality.");

    const double off_grid_key = 0.91337;
    clip_b.channels[1].times[1] = off_grid_key;
    const auto off_grid_result = first_difference(a, clip_a, b, clip_b, pairs);
    check(off_grid_result && off_grid_result->time == off_grid_key, "The scan must include off-grid keyframes.");
    clip_b.duration = 0.8;
    check(!first_difference(a, clip_a, b, clip_b, pairs), "The scan must stop at the shorter clip.");

    same = copy;
    same.nodes[2].parent = 0;
    same.nodes[2].name = "Hinge";
    try {
        (void)match_joints(a, same);
    } catch (const std::runtime_error& error) {
        check(std::string_view(error.what()).find("ambiguous rig path") != std::string_view::npos,
              "Ambiguity diagnostics must identify the rig path.");
        return;
    }
    throw std::runtime_error("A duplicate joint path must block comparison.");
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 2) {
        return 1;
    }
    try {
        verify(std::filesystem::u8path(argv[1]));
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
