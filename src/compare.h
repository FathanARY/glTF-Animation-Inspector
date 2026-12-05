#pragma once

#include "pose.h"

namespace inspector {

struct JointPair {
    std::string path;
    std::size_t a;
    std::size_t parent_a;
    std::size_t b;
    std::size_t parent_b;
};

struct JointDelta {
    double position_mm;
    double rotation_degrees;
};

struct Difference {
    double time;
    std::vector<std::size_t> rows;
};

inline constexpr double position_tolerance_mm = 1.0;
inline constexpr double rotation_tolerance_degrees = 0.1;
inline constexpr double samples_per_second = 60.0;

std::vector<JointPair> match_joints(const Asset& a, const Asset& b);
void compare_pose(const std::vector<JointPair>& pairs, const Pose& a, const Pose& b,
                  std::vector<JointDelta>& deltas);
bool exceeds_tolerance(const JointDelta& delta);
std::optional<Difference> first_difference(const Asset& a, const Clip& clip_a,
                                           const Asset& b, const Clip& clip_b,
                                           const std::vector<JointPair>& pairs);

} // namespace inspector
