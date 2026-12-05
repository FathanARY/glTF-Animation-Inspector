#pragma once

#include "glb.h"

namespace inspector {

struct Pose {
    std::vector<glm::dmat4> world;
};

Pose evaluate_pose(const Asset& asset, const Clip& clip, double time);
std::vector<glm::dmat4> skin_matrices(const Asset& asset, const Pose& pose);
void deform_positions(const Primitive& primitive, const Pose& pose,
                      const std::vector<glm::dmat4>& joint_matrices,
                      std::vector<glm::vec3>& positions);

} // namespace inspector
