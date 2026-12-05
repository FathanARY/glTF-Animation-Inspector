#include "pose.h"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {

void distance_is(double actual, double expected, const char* message)
{
    if (!std::isfinite(actual) || std::abs(actual - expected) > 0.000001) {
        throw std::runtime_error(message);
    }
}

void verify(const std::filesystem::path& directory)
{
    using namespace inspector;
    const auto baseline = load_glb(directory / "A.glb");
    const auto changed = load_glb(directory / "B.glb");
    auto clip = changed.clips.front();
    const auto a = evaluate_pose(baseline, baseline.clips.front(), 1.0);
    const auto before = evaluate_pose(changed, clip, 0.999);
    const auto after = evaluate_pose(changed, clip, 1.0);
    distance_is(a.world[0][3].x, 0.12, "Root motion should interpolate by time.");
    distance_is(before.world[1][3].x - before.world[0][3].x, 0.0, "STEP must hold the previous key.");
    distance_is(after.world[1][3].x - a.world[1][3].x, 0.02, "STEP must switch at the exact key.");
    const double turn = glm::radians(15.0);
    distance_is(after.world[2][3].x, 0.14 - 0.65 * std::sin(turn), "Tip must inherit the hinge motion.");
    distance_is(evaluate_pose(changed, clip, -0.5).world[0][3].x, 0.0, "Clamp before the first key.");
    distance_is(evaluate_pose(changed, clip, 20.0).world[0][3].x, 0.24, "Clamp after the last key.");

    auto& rotation = clip.channels[2];
    rotation.interpolation = Interpolation::linear;
    rotation.times = {0.0, 2.0};
    const auto end = glm::angleAxis(glm::radians(90.0), glm::dvec3(0.0, 0.0, 1.0));
    rotation.values = {{0.0, 0.0, 0.0, 1.0}, {-end.x, -end.y, -end.z, -end.w}};
    const auto halfway = evaluate_pose(changed, clip, 1.0);
    distance_is(halfway.world[1][1].x, -std::sqrt(0.5), "SLERP must follow the shortest rotation.");

    const auto palette = skin_matrices(changed, after);
    const auto& primitive = changed.primitives[1];
    std::vector<glm::vec3> positions;
    deform_positions(primitive, after, palette, positions);
    const auto source = primitive.vertices.front().position;
    const double expected_x = 0.14 + source.x * std::cos(turn) - (source.y - 0.65) * std::sin(turn);
    distance_is(positions.front().x, expected_x, "A bound vertex must follow the posed joint around its bind origin.");

    auto blended = primitive;
    auto& vertex = blended.vertices.front();
    vertex.joints = {0, 1, 0, 0};
    vertex.weights = {0.25f, 0.75f, 0.0f, 0.0f};
    deform_positions(blended, after, palette, positions);
    distance_is(positions.front().x, 0.25 * (source.x + 0.12) + 0.75 * expected_x,
                "A vertex must blend the transforms of its influencing joints.");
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
