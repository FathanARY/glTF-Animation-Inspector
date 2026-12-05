#include "compare.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace inspector {
namespace {

struct JointLocation {
    std::size_t node;
    std::size_t parent_joint;
};

std::string path_segment(std::string_view name)
{
    std::string escaped;
    for (const char character : name) {
        if (character == '/') {
            escaped += "~1";
        } else if (character == '~') {
            escaped += "~0";
        } else {
            escaped += character;
        }
    }
    return escaped;
}

std::map<std::string, JointLocation> joint_paths(const Asset& asset, const char* side)
{
    std::vector<bool> needed(asset.nodes.size());
    std::vector<bool> is_joint(asset.nodes.size());
    for (const auto joint : asset.skin.joints) {
        if (is_joint[joint]) {
            throw std::runtime_error(std::string(side) + " references one joint twice.");
        }
        is_joint[joint] = true;
        for (auto node = joint; node != no_node && !needed[node]; node = asset.nodes[node].parent) {
            needed[node] = true;
        }
    }

    std::set<std::string> used_paths;
    std::map<std::string, JointLocation> joints;
    std::vector<std::string> paths(asset.nodes.size());
    std::vector<std::size_t> nearest(asset.nodes.size(), no_node);
    for (const auto index : asset.scene_order) {
        if (!needed[index]) {
            continue;
        }
        const auto& node = asset.nodes[index];
        const std::string parent_path = node.parent == no_node ? "" : paths[node.parent] + "/";
        if (node.name.empty()) {
            throw std::runtime_error(std::string(side) + " has an unnamed rig node at " + parent_path + "<unnamed>.");
        }
        auto& path = paths[index];
        path = parent_path + path_segment(node.name);
        if (!used_paths.insert(path).second) {
            throw std::runtime_error(std::string(side) + " has an ambiguous rig path: " + path);
        }
        if (node.parent != no_node) {
            nearest[index] = is_joint[node.parent] ? node.parent : nearest[node.parent];
        }
        if (is_joint[index]) {
            joints.emplace(path, JointLocation{index, nearest[index]});
        }
    }
    return joints;
}

glm::dmat4 relative_transform(const Pose& pose, std::size_t joint, std::size_t parent)
{
    if (parent == no_node) {
        return pose.world[joint];
    }
    return glm::inverse(pose.world[parent]) * pose.world[joint];
}

glm::dquat orientation(const glm::dmat4& transform, const std::string& path)
{
    // The rotation is well-defined when the relative basis is a proper rotation times one positive scale.
    constexpr double epsilon = 0.00001;
    glm::dmat3 basis(transform);
    const double scale = glm::length(basis[0]);
    if (scale > 0.0 && std::isfinite(scale)) {
        basis /= scale;
        const auto gram = glm::transpose(basis) * basis;
        bool orthonormal = true;
        for (int column = 0; column < 3; ++column) {
            for (int row = 0; row < 3; ++row) {
                const double expected = column == row ? 1.0 : 0.0;
                orthonormal = orthonormal && std::abs(gram[column][row] - expected) < epsilon;
            }
        }
        if (orthonormal && glm::determinant(basis) > 0.0) {
            return glm::normalize(glm::quat_cast(basis));
        }
    }
    throw std::runtime_error("Unsupported scale at " + path + ". Comparison needs a positive uniform relative scale.");
}

} // namespace

std::vector<JointPair> match_joints(const Asset& a, const Asset& b)
{
    const auto paths_a = joint_paths(a, "A");
    const auto paths_b = joint_paths(b, "B");
    std::vector<JointPair> result;
    result.reserve(paths_a.size());
    for (const auto& entry : paths_a) {
        const auto& path = entry.first;
        const auto match = paths_b.find(path);
        if (match == paths_b.end()) {
            throw std::runtime_error("No matching joint in B: " + path);
        }
        result.push_back({path, entry.second.node, entry.second.parent_joint,
                          match->second.node, match->second.parent_joint});
    }
    if (paths_a.size() != paths_b.size()) {
        for (const auto& entry : paths_b) {
            if (paths_a.find(entry.first) == paths_a.end()) {
                throw std::runtime_error("No matching joint in A: " + entry.first);
            }
        }
    }
    return result;
}

void compare_pose(const std::vector<JointPair>& pairs, const Pose& a, const Pose& b,
                  std::vector<JointDelta>& deltas)
{
    deltas.clear();
    deltas.reserve(pairs.size());
    for (const auto& pair : pairs) {
        const auto transform_a = relative_transform(a, pair.a, pair.parent_a);
        const auto transform_b = relative_transform(b, pair.b, pair.parent_b);
        const auto rotation_a = orientation(transform_a, pair.path);
        const auto rotation_b = orientation(transform_b, pair.path);
        const double cosine = std::clamp(std::abs(glm::dot(rotation_a, rotation_b)), 0.0, 1.0);
        deltas.push_back({
            1000.0 * glm::length(glm::dvec3(transform_a[3] - transform_b[3])),
            glm::degrees(2.0 * std::acos(cosine)),
        });
    }
}

bool exceeds_tolerance(const JointDelta& delta)
{
    return delta.position_mm > position_tolerance_mm || delta.rotation_degrees > rotation_tolerance_degrees;
}

std::optional<Difference> first_difference(const Asset& a, const Clip& clip_a,
                                           const Asset& b, const Clip& clip_b,
                                           const std::vector<JointPair>& pairs)
{
    const double end = std::min(clip_a.duration, clip_b.duration);
    constexpr double max_regular_samples = 360000.0;
    if (end * samples_per_second > max_regular_samples) {
        throw std::runtime_error("Clips longer than 100 minutes exceed the 60 Hz scan limit.");
    }

    std::vector<double> times{end};
    const auto regular_samples = static_cast<std::size_t>(end * samples_per_second);
    times.reserve(regular_samples + 2);
    for (std::size_t index = 0; index <= regular_samples; ++index) {
        times.push_back(static_cast<double>(index) / samples_per_second);
    }
    for (const auto* clip : {&clip_a, &clip_b}) {
        for (const auto& channel : clip->channels) {
            const auto last = std::upper_bound(channel.times.begin(), channel.times.end(), end);
            times.insert(times.end(), channel.times.begin(), last);
        }
    }
    std::sort(times.begin(), times.end());
    times.erase(std::unique(times.begin(), times.end()), times.end());

    std::vector<JointDelta> deltas;
    for (const auto time : times) {
        const auto pose_a = evaluate_pose(a, clip_a, time);
        const auto pose_b = evaluate_pose(b, clip_b, time);
        compare_pose(pairs, pose_a, pose_b, deltas);
        Difference difference{time, {}};
        for (std::size_t row = 0; row < deltas.size(); ++row) {
            if (exceeds_tolerance(deltas[row])) {
                difference.rows.push_back(row);
            }
        }
        if (!difference.rows.empty()) {
            return difference;
        }
    }
    return std::nullopt;
}

} // namespace inspector
