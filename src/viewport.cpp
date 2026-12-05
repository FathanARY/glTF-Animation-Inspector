#include "viewport.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>

#include <GL/glew.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include <stb_image.h>

namespace inspector {
namespace {

constexpr char vertex_source[] = R"(
#version 330 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec2 uv;
uniform mat4 view_projection;
out vec2 texture_uv;
out vec3 world_position;
void main() {
    texture_uv = uv;
    world_position = position;
    gl_Position = view_projection * vec4(position, 1.0);
}
)";

constexpr char fragment_source[] = R"(
#version 330 core
in vec2 texture_uv;
in vec3 world_position;
uniform sampler2D base_texture;
uniform vec4 tint;
uniform bool textured;
uniform bool surface;
out vec4 pixel;
void main() {
    vec4 base = textured ? texture(base_texture, texture_uv) * tint : tint;
    if (surface) {
        vec3 normal = normalize(cross(dFdx(world_position), dFdy(world_position)));
        float shade = 0.60 + 0.40 * max(dot(normal, normalize(vec3(0.45, 0.80, 0.65))), 0.0);
        base.rgb = pow(clamp(base.rgb * shade, 0.0, 1.0), vec3(1.0 / 2.2));
    }
    pixel = base;
}
)";

GLuint compile_shader(GLenum type, const char* source)
{
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        std::array<char, 1024> log{};
        glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
        glDeleteShader(shader);
        throw std::runtime_error(std::string("Could not compile a viewport shader: ") + log.data());
    }
    return shader;
}

GLuint build_program()
{
    const GLuint vertex = compile_shader(GL_VERTEX_SHADER, vertex_source);
    GLuint fragment = 0;
    try {
        fragment = compile_shader(GL_FRAGMENT_SHADER, fragment_source);
    } catch (...) {
        glDeleteShader(vertex);
        throw;
    }
    const GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);

    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        std::array<char, 1024> log{};
        glGetProgramInfoLog(program, static_cast<GLsizei>(log.size()), nullptr, log.data());
        glDeleteProgram(program);
        throw std::runtime_error(std::string("Could not link the viewport shader program: ") + log.data());
    }
    return program;
}

GLuint upload_texture(const std::vector<std::uint8_t>& bytes)
{
    if (bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        throw std::runtime_error("An embedded texture is too large to decode.");
    }
    const auto size = static_cast<int>(bytes.size());
    int width = 0;
    int height = 0;
    int components = 0;
    if (!stbi_info_from_memory(bytes.data(), size, &width, &height, &components)) {
        throw std::runtime_error("Could not read an embedded PNG or JPEG texture.");
    }
    GLint max_size = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_size);
    if (width > max_size || height > max_size || width < 1 || height < 1) {
        throw std::runtime_error("An embedded texture exceeds the graphics device's size limit.");
    }

    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(bytes.data(), size, &width, &height, &components, STBI_rgb_alpha), stbi_image_free);
    if (!pixels) {
        throw std::runtime_error("Could not decode an embedded PNG or JPEG texture.");
    }
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.get());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D);
    return texture;
}

glm::vec3 location(const Pose& pose, std::size_t node)
{
    return glm::vec3(pose.world[node][3]);
}

} // namespace

Textures::Textures(const Asset& asset)
{
    ids_.reserve(asset.images.size());
    try {
        for (const auto& image : asset.images) {
            ids_.push_back(upload_texture(image));
        }
    } catch (...) {
        glDeleteTextures(static_cast<GLsizei>(ids_.size()), ids_.data());
        throw;
    }
}

Textures::~Textures()
{
    glDeleteTextures(static_cast<GLsizei>(ids_.size()), ids_.data());
}

void Camera::frame(const std::vector<ViewLayer>& layers)
{
    if (layers.empty()) {
        return;
    }
    glm::vec3 low(std::numeric_limits<float>::max());
    glm::vec3 high(std::numeric_limits<float>::lowest());
    std::vector<glm::vec3> positions;
    for (const auto& layer : layers) {
        const auto palette = skin_matrices(layer.asset, layer.pose);
        for (const auto& primitive : layer.asset.primitives) {
            deform_positions(primitive, layer.pose, palette, positions);
            for (const auto& point : positions) {
                low = glm::min(low, point);
                high = glm::max(high, point);
            }
        }
    }
    focus = (low + high) * 0.5f;
    radius = std::max(0.02f, glm::length(high - low) * 0.5f);
    distance = 2.9f * radius;
}

void Camera::orbit(float dx, float dy)
{
    yaw -= dx * 0.008f;
    pitch = std::clamp(pitch + dy * 0.008f, -1.5f, 1.5f);
}

void Camera::zoom(float wheel)
{
    distance = std::clamp(distance * std::exp(-wheel * 0.15f), radius * 0.20f, radius * 30.0f);
}

Viewport::Viewport()
    : program_(build_program())
{
    glGenVertexArrays(1, &vertex_array_);
    glGenBuffers(1, &vertex_buffer_);
    glGenBuffers(1, &index_buffer_);
    glGenFramebuffers(1, &framebuffer_);
    glGenTextures(1, &color_);
    glGenRenderbuffers(1, &depth_);

    glBindVertexArray(vertex_array_);
    glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_buffer_);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(RenderVertex),
                          reinterpret_cast<void*>(offsetof(RenderVertex, position)));
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(RenderVertex),
                          reinterpret_cast<void*>(offsetof(RenderVertex, uv)));
    glBindVertexArray(0);
    mvp_uniform_ = glGetUniformLocation(program_, "view_projection");
    color_uniform_ = glGetUniformLocation(program_, "tint");
    textured_uniform_ = glGetUniformLocation(program_, "textured");
    surface_uniform_ = glGetUniformLocation(program_, "surface");
}

Viewport::~Viewport()
{
    glDeleteRenderbuffers(1, &depth_);
    glDeleteTextures(1, &color_);
    glDeleteFramebuffers(1, &framebuffer_);
    glDeleteBuffers(1, &index_buffer_);
    glDeleteBuffers(1, &vertex_buffer_);
    glDeleteVertexArrays(1, &vertex_array_);
    glDeleteProgram(program_);
}

void Viewport::resize(int width, int height)
{
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    if (width == width_ && height == height_) {
        return;
    }
    glBindTexture(GL_TEXTURE_2D, color_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, depth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth_);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        throw std::runtime_error("Could not create the viewport framebuffer.");
    }
    width_ = width;
    height_ = height;
}

void Viewport::draw_vertices(unsigned int mode, const glm::vec4& color)
{
    glUniform4fv(color_uniform_, 1, glm::value_ptr(color));
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices_.size() * sizeof(RenderVertex)),
                 vertices_.data(), GL_STREAM_DRAW);
    glDrawArrays(mode, 0, static_cast<GLsizei>(vertices_.size()));
}

void Viewport::draw_grid(float radius)
{
    const auto spacing = radius / 5.0f;
    const auto edge = 12.0f * spacing;
    vertices_.clear();
    for (int line = -12; line <= 12; ++line) {
        const auto offset = static_cast<float>(line) * spacing;
        vertices_.push_back({{offset, 0.0f, -edge}, {}});
        vertices_.push_back({{offset, 0.0f, edge}, {}});
        vertices_.push_back({{-edge, 0.0f, offset}, {}});
        vertices_.push_back({{edge, 0.0f, offset}, {}});
    }
    draw_vertices(GL_LINES, {0.18f, 0.22f, 0.28f, 1.0f});
    vertices_ = {{{-edge, 0.0f, 0.0f}, {}}, {{edge, 0.0f, 0.0f}, {}}};
    draw_vertices(GL_LINES, {0.42f, 0.24f, 0.27f, 1.0f});
    vertices_ = {{{0.0f, 0.0f, -edge}, {}}, {{0.0f, 0.0f, edge}, {}}};
    draw_vertices(GL_LINES, {0.21f, 0.31f, 0.47f, 1.0f});
}

void Viewport::draw_mesh(const ViewLayer& layer)
{
    const auto palette = skin_matrices(layer.asset, layer.pose);
    for (const auto& primitive : layer.asset.primitives) {
        deform_positions(primitive, layer.pose, palette, positions_);
        vertices_.resize(positions_.size());
        for (std::size_t index = 0; index < positions_.size(); ++index) {
            vertices_[index] = {positions_[index], primitive.vertices[index].uv};
        }
        glUniform4fv(color_uniform_, 1, glm::value_ptr(primitive.color));
        glUniform1i(textured_uniform_, primitive.image.has_value());
        glBindTexture(GL_TEXTURE_2D, primitive.image ? layer.textures[*primitive.image] : 0);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices_.size() * sizeof(RenderVertex)),
                     vertices_.data(), GL_STREAM_DRAW);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(primitive.indices.size() * sizeof(std::uint32_t)),
                     primitive.indices.data(), GL_STREAM_DRAW);
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(primitive.indices.size()), GL_UNSIGNED_INT, nullptr);
    }
}

void Viewport::draw_skeleton(const ViewLayer& layer)
{
    std::vector<bool> joints(layer.asset.nodes.size());
    for (const auto joint : layer.asset.skin.joints) {
        joints[joint] = true;
    }
    vertices_.clear();
    for (const auto joint : layer.asset.skin.joints) {
        auto parent = layer.asset.nodes[joint].parent;
        while (parent != no_node && !joints[parent]) {
            parent = layer.asset.nodes[parent].parent;
        }
        if (parent != no_node) {
            vertices_.push_back({location(layer.pose, parent), {}});
            vertices_.push_back({location(layer.pose, joint), {}});
        }
    }
    draw_vertices(GL_LINES, layer.skeleton_color);
    vertices_.clear();
    for (const auto joint : layer.asset.skin.joints) {
        vertices_.push_back({location(layer.pose, joint), {}});
    }
    glPointSize(layer.point_size);
    draw_vertices(GL_POINTS, layer.skeleton_color);
    if (layer.selected_joint != no_node) {
        const auto center = location(layer.pose, layer.selected_joint);
        vertices_ = {{center, {}}};
        glPointSize(layer.point_size + 6.0f);
        draw_vertices(GL_POINTS, {0.95f, 0.97f, 1.0f, 1.0f});
        glPointSize(layer.point_size);
        draw_vertices(GL_POINTS, layer.skeleton_color);
    }
}

unsigned int Viewport::draw(int width, int height, const Camera& camera, const std::vector<ViewLayer>& layers)
{
    resize(width, height);
    glViewport(0, 0, width, height);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClearColor(0.085f, 0.105f, 0.14f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const glm::vec3 direction(std::sin(camera.yaw) * std::cos(camera.pitch),
                             std::sin(camera.pitch), std::cos(camera.yaw) * std::cos(camera.pitch));
    const auto view = glm::lookAt(camera.focus + direction * camera.distance, camera.focus,
                                  glm::vec3(0.0f, 1.0f, 0.0f));
    const auto projection = glm::perspective(glm::radians(42.0f),
                                             static_cast<float>(width) / static_cast<float>(height),
                                             camera.radius * 0.005f, camera.radius * 80.0f);
    const auto view_projection = projection * view;
    glUseProgram(program_);
    glUniformMatrix4fv(mvp_uniform_, 1, GL_FALSE, glm::value_ptr(view_projection));
    glUniform1i(textured_uniform_, GL_FALSE);
    glUniform1i(surface_uniform_, GL_FALSE);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(vertex_array_);
    glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
    draw_grid(camera.radius);
    glUniform1i(surface_uniform_, GL_TRUE);
    for (const auto& layer : layers) {
        if (layer.show_surface) {
            draw_mesh(layer);
        }
    }
    glDisable(GL_DEPTH_TEST);
    glUniform1i(textured_uniform_, GL_FALSE);
    glUniform1i(surface_uniform_, GL_FALSE);
    for (const auto& layer : layers) {
        if (layer.show_skeleton) {
            draw_skeleton(layer);
        }
    }
    glBindVertexArray(0);
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return color_;
}

} // namespace inspector
