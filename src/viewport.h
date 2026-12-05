#pragma once

#include "pose.h"

namespace inspector {

class Textures {
public:
    explicit Textures(const Asset& asset);
    ~Textures();

    Textures(const Textures&) = delete;
    Textures& operator=(const Textures&) = delete;

    unsigned int operator[](std::size_t index) const { return ids_[index]; }

private:
    std::vector<unsigned int> ids_;
};

struct ViewLayer {
    const Asset& asset;
    const Pose& pose;
    const Textures& textures;
    glm::vec4 skeleton_color;
    bool show_surface = true;
    bool show_skeleton = true;
    std::size_t selected_joint = no_node;
    float point_size = 7.0f;
};

struct Camera {
    glm::vec3 focus{0.0f, 0.6f, 0.0f};
    float radius = 1.0f;
    float distance = 3.0f;
    float yaw = 0.65f;
    float pitch = 0.24f;

    void frame(const std::vector<ViewLayer>& layers);
    void orbit(float dx, float dy);
    void zoom(float wheel);
};

class Viewport {
public:
    Viewport();
    ~Viewport();

    Viewport(const Viewport&) = delete;
    Viewport& operator=(const Viewport&) = delete;

    unsigned int draw(int width, int height, const Camera& camera, const std::vector<ViewLayer>& layers);

private:
    struct RenderVertex {
        glm::vec3 position;
        glm::vec2 uv;
    };

    void resize(int width, int height);
    void draw_grid(float radius);
    void draw_mesh(const ViewLayer& layer);
    void draw_skeleton(const ViewLayer& layer);
    void draw_vertices(unsigned int mode, const glm::vec4& color);

    unsigned int program_ = 0;
    unsigned int vertex_array_ = 0;
    unsigned int vertex_buffer_ = 0;
    unsigned int index_buffer_ = 0;
    unsigned int framebuffer_ = 0;
    unsigned int color_ = 0;
    unsigned int depth_ = 0;
    int mvp_uniform_ = -1;
    int color_uniform_ = -1;
    int textured_uniform_ = -1;
    int surface_uniform_ = -1;
    int width_ = 0;
    int height_ = 0;
    std::vector<RenderVertex> vertices_;
    std::vector<glm::vec3> positions_;
};

} // namespace inspector
