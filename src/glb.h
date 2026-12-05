#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace inspector {

inline constexpr std::size_t no_node = std::numeric_limits<std::size_t>::max();

struct Transform {
    glm::dvec3 translation{0.0};
    glm::dquat rotation{1.0, 0.0, 0.0, 0.0};
    glm::dvec3 scale{1.0};
};

struct Node {
    std::string name;
    std::size_t parent = no_node;
    Transform transform;
    std::optional<glm::dmat4> matrix;
};

struct Vertex {
    glm::vec3 position{0.0f};
    glm::vec2 uv{0.0f};
    glm::uvec4 joints{0};
    glm::vec4 weights{1.0f, 0.0f, 0.0f, 0.0f};
};

struct Primitive {
    std::size_t node = no_node;
    bool skinned = false;
    glm::vec4 color{1.0f};
    std::optional<std::size_t> image;
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
};

struct Skin {
    std::vector<std::size_t> joints;
    std::vector<glm::dmat4> inverse_bind;
};

enum class Target { translation, rotation, scale };
enum class Interpolation { step, linear };

struct Channel {
    std::size_t node = no_node;
    Target target = Target::translation;
    Interpolation interpolation = Interpolation::linear;
    std::vector<double> times;
    std::vector<glm::dvec4> values;
};

struct Clip {
    std::string name;
    double duration = 0.0;
    std::vector<Channel> channels;
};

struct Asset {
    std::vector<Node> nodes;
    std::vector<std::size_t> scene_order;
    Skin skin;
    std::vector<Primitive> primitives;
    std::vector<std::vector<std::uint8_t>> images;
    std::vector<Clip> clips;
};

Asset load_glb(const std::filesystem::path& file);

} // namespace inspector
