#include "pose.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <glm/gtc/matrix_transform.hpp>

namespace inspector {
namespace {

glm::dquat quaternion(const glm::dvec4& xyzw)
{
    return {xyzw.w, xyzw.x, xyzw.y, xyzw.z};
}

glm::dvec4 sample(const Channel& channel, double time)
{
    if (time <= channel.times.front()) {
        return channel.values.front();
    }
    if (time >= channel.times.back()) {
        return channel.values.back();
    }
    const auto upper = std::upper_bound(channel.times.begin(), channel.times.end(), time);
    const auto right = static_cast<std::size_t>(upper - channel.times.begin());
    const auto left = right - 1;
    if (channel.interpolation == Interpolation::step) {
        return channel.values[left];
    }
    const double fraction = (time - channel.times[left]) / (channel.times[right] - channel.times[left]);
    if (channel.target == Target::rotation) {
        const auto rotation = glm::normalize(
            glm::slerp(quaternion(channel.values[left]), quaternion(channel.values[right]), fraction));
        return {rotation.x, rotation.y, rotation.z, rotation.w};
    }
    return glm::mix(channel.values[left], channel.values[right], fraction);
}

glm::dmat4 local_matrix(const Transform& local)
{
    return glm::translate(glm::dmat4(1.0), local.translation) *
           glm::mat4_cast(local.rotation) *
           glm::scale(glm::dmat4(1.0), local.scale);
}

} // namespace

Pose evaluate_pose(const Asset& asset, const Clip& clip, double time)
{
    if (!std::isfinite(time)) {
        throw std::invalid_argument("Pose time must be finite.");
    }
    std::vector<Transform> local;
    local.reserve(asset.nodes.size());
    for (const auto& node : asset.nodes) {
        local.push_back(node.transform);
    }
    for (const auto& channel : clip.channels) {
        const auto value = sample(channel, time);
        auto& transform = local[channel.node];
        switch (channel.target) {
        case Target::translation: transform.translation = glm::dvec3(value); break;
        case Target::rotation: transform.rotation = quaternion(value); break;
        case Target::scale: transform.scale = glm::dvec3(value); break;
        }
    }

    Pose pose;
    pose.world.resize(asset.nodes.size(), glm::dmat4(1.0));
    for (const auto index : asset.scene_order) {
        const auto& node = asset.nodes[index];
        const auto matrix = node.matrix ? *node.matrix : local_matrix(local[index]);
        pose.world[index] = node.parent == no_node ? matrix : pose.world[node.parent] * matrix;
    }
    return pose;
}

std::vector<glm::dmat4> skin_matrices(const Asset& asset, const Pose& pose)
{
    std::vector<glm::dmat4> palette;
    palette.reserve(asset.skin.joints.size());
    for (std::size_t offset = 0; offset < asset.skin.joints.size(); ++offset) {
        palette.push_back(pose.world[asset.skin.joints[offset]] * asset.skin.inverse_bind[offset]);
    }
    return palette;
}

void deform_positions(const Primitive& primitive, const Pose& pose,
                      const std::vector<glm::dmat4>& joint_matrices,
                      std::vector<glm::vec3>& positions)
{
    positions.clear();
    positions.reserve(primitive.vertices.size());
    for (const auto& vertex : primitive.vertices) {
        const glm::dvec4 source(vertex.position, 1.0);
        if (primitive.skinned) {
            glm::dvec4 result(0.0);
            for (int influence = 0; influence < 4; ++influence) {
                if (vertex.weights[influence] > 0.0f) {
                    result += static_cast<double>(vertex.weights[influence]) *
                              (joint_matrices[vertex.joints[influence]] * source);
                }
            }
            // The joint palette already transforms the skinned vertices into scene space.
            positions.emplace_back(result);
        } else {
            positions.emplace_back(pose.world[primitive.node] * source);
        }
    }
}

} // namespace inspector
