#include "glb.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <string_view>
#include <utility>

#include <glm/gtc/type_ptr.hpp>

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

namespace inspector {
namespace {

void require(bool condition, const char* message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::vector<char> read_bytes(const std::filesystem::path& file)
{
    std::ifstream stream(file, std::ios::binary | std::ios::ate);
    require(stream.is_open(), "Could not open the GLB file.");
    const std::streamoff size = stream.tellg();
    require(size > 0, "The GLB file is empty or could not be read.");
    std::vector<char> bytes(static_cast<std::size_t>(size));
    stream.seekg(0);
    require(static_cast<bool>(stream.read(bytes.data(), size)), "Could not read the complete GLB file.");
    return bytes;
}

std::vector<float> unpack(const cgltf_accessor* accessor, cgltf_type type, const char* message)
{
    require(accessor && accessor->type == type, message);
    const std::size_t width = cgltf_num_components(type);
    require(accessor->count > 0 && accessor->count <= std::vector<float>{}.max_size() / width, message);
    std::vector<float> values(accessor->count * width);
    require(cgltf_accessor_unpack_floats(accessor, values.data(), values.size()) == values.size(), message);
    require(std::all_of(values.begin(), values.end(), [](float value) { return std::isfinite(value); }), message);
    return values;
}

glm::dquat rotation_from(const float* xyzw)
{
    const glm::dquat rotation(xyzw[3], xyzw[0], xyzw[1], xyzw[2]);
    const double length = glm::length(rotation);
    require(std::isfinite(length) && length > 0.0, "Invalid node rotation.");
    return rotation / length;
}

void load_nodes(const cgltf_data& data, Asset& asset)
{
    asset.nodes.resize(data.nodes_count);
    for (std::size_t index = 0; index < data.nodes_count; ++index) {
        const auto& input = data.nodes[index];
        auto& node = asset.nodes[index];
        if (input.name) {
            node.name = input.name;
        }
        if (input.parent) {
            node.parent = cgltf_node_index(&data, input.parent);
        }
        if (input.has_matrix) {
            node.matrix = glm::dmat4(glm::make_mat4(input.matrix));
        } else {
            node.transform.translation = glm::make_vec3(input.translation);
            node.transform.rotation = rotation_from(input.rotation);
            node.transform.scale = glm::make_vec3(input.scale);
        }
    }
}

std::vector<bool> select_scene(const cgltf_data& data, Asset& asset)
{
    require(data.scenes_count > 0, "The GLB contains no scene.");
    const auto& scene = data.scene ? *data.scene : data.scenes[0];
    std::vector<const cgltf_node*> pending;
    for (std::size_t index = scene.nodes_count; index > 0; --index) {
        pending.push_back(scene.nodes[index - 1]);
    }
    std::vector<bool> active(data.nodes_count);
    while (!pending.empty()) {
        const auto* node = pending.back();
        pending.pop_back();
        const std::size_t index = cgltf_node_index(&data, node);
        require(!active[index], "The active scene references a node more than once.");
        active[index] = true;
        asset.scene_order.push_back(index);
        for (std::size_t child = node->children_count; child > 0; --child) {
            pending.push_back(node->children[child - 1]);
        }
    }
    return active;
}

void load_skin(const cgltf_data& data, const std::vector<bool>& active, Asset& asset)
{
    const cgltf_skin* skin = nullptr;
    for (const auto index : asset.scene_order) {
        const auto& node = data.nodes[index];
        if (node.skin && node.mesh) {
            require(!skin || skin == node.skin, "The active scene uses more than one skin.");
            skin = node.skin;
        }
    }
    require(skin && skin->joints_count > 0, "The active scene contains no skinned mesh.");
    for (std::size_t index = 0; index < skin->joints_count; ++index) {
        const auto joint = cgltf_node_index(&data, skin->joints[index]);
        require(active[joint], "A joint lies outside the active scene.");
        asset.skin.joints.push_back(joint);
    }

    asset.skin.inverse_bind.resize(skin->joints_count, glm::dmat4(1.0));
    if (skin->inverse_bind_matrices) {
        const auto values = unpack(skin->inverse_bind_matrices, cgltf_type_mat4, "Invalid inverse bind matrices.");
        require(values.size() / 16 >= skin->joints_count, "There is no inverse bind matrix for a joint.");
        for (std::size_t index = 0; index < skin->joints_count; ++index) {
            asset.skin.inverse_bind[index] = glm::make_mat4(values.data() + index * 16);
        }
    }
}

void load_images(const cgltf_data& data, Asset& asset)
{
    asset.images.resize(data.images_count);
    for (std::size_t index = 0; index < data.images_count; ++index) {
        const auto& image = data.images[index];
        require(image.buffer_view && !image.uri, "Only embedded GLB images are supported.");
        const std::string_view mime = image.mime_type ? image.mime_type : "";
        require(mime == "image/png" || mime == "image/jpeg", "Only PNG and JPEG textures are supported.");
        const auto* bytes = cgltf_buffer_view_data(image.buffer_view);
        require(bytes && image.buffer_view->size > 0, "An embedded texture has no data.");
        asset.images[index].assign(bytes, bytes + image.buffer_view->size);
    }
}

const cgltf_accessor* attribute(const cgltf_primitive& input, cgltf_attribute_type type)
{
    return cgltf_find_accessor(&input, type, 0);
}

void load_vertices(const cgltf_primitive& input, std::size_t joint_count, Primitive& primitive)
{
    const auto positions = unpack(attribute(input, cgltf_attribute_type_position), cgltf_type_vec3,
                                  "Invalid vertex positions.");
    primitive.vertices.resize(positions.size() / 3);
    for (std::size_t index = 0; index < primitive.vertices.size(); ++index) {
        primitive.vertices[index].position = glm::make_vec3(positions.data() + index * 3);
    }

    const auto* texcoords = attribute(input, cgltf_attribute_type_texcoord);
    require(!primitive.image || texcoords, "A base color texture needs TEXCOORD_0.");
    if (texcoords) {
        const auto uv = unpack(texcoords, cgltf_type_vec2, "Invalid TEXCOORD_0 attribute.");
        require(uv.size() / 2 == primitive.vertices.size(), "Texture coordinate count differs from vertex count.");
        for (std::size_t index = 0; index < primitive.vertices.size(); ++index) {
            primitive.vertices[index].uv = glm::make_vec2(uv.data() + index * 2);
        }
    }
    if (!primitive.skinned) {
        return;
    }

    for (std::size_t index = 0; index < input.attributes_count; ++index) {
        const auto& input_attribute = input.attributes[index];
        const bool skin_attribute = input_attribute.type == cgltf_attribute_type_joints ||
                                    input_attribute.type == cgltf_attribute_type_weights;
        require(!skin_attribute || input_attribute.index == 0, "Only one set of four skin weights is supported.");
    }
    const auto* joint_indices = attribute(input, cgltf_attribute_type_joints);
    require(joint_indices && !joint_indices->normalized &&
                (joint_indices->component_type == cgltf_component_type_r_8u ||
                 joint_indices->component_type == cgltf_component_type_r_16u),
            "Invalid JOINTS_0 attribute.");
    const auto joints = unpack(joint_indices, cgltf_type_vec4, "Invalid JOINTS_0 attribute.");
    const auto weights = unpack(attribute(input, cgltf_attribute_type_weights), cgltf_type_vec4,
                                "Invalid WEIGHTS_0 attribute.");
    require(joints.size() / 4 == primitive.vertices.size() && joints.size() == weights.size(),
            "Skin attribute count differs from vertex count.");

    for (std::size_t index = 0; index < primitive.vertices.size(); ++index) {
        auto& vertex = primitive.vertices[index];
        double total = 0.0;
        for (int influence = 0; influence < 4; ++influence) {
            const auto offset = index * 4 + static_cast<std::size_t>(influence);
            const auto joint = static_cast<std::size_t>(joints[offset]);
            require(joint < joint_count && weights[offset] >= 0.0f, "A vertex has an invalid skin influence.");
            vertex.joints[influence] = static_cast<unsigned int>(joint);
            vertex.weights[influence] = weights[offset];
            total += weights[offset];
        }
        require(total > 0.0, "A skinned vertex has zero total weight.");
        vertex.weights = glm::vec4(glm::dvec4(vertex.weights) / total);
    }
}

void load_indices(const cgltf_accessor* source, Primitive& primitive)
{
    if (source) {
        require(source->type == cgltf_type_scalar && !source->is_sparse, "Unsupported triangle index accessor.");
        primitive.indices.resize(source->count);
        require(cgltf_accessor_unpack_indices(source, primitive.indices.data(), sizeof(std::uint32_t),
                                             primitive.indices.size()) == primitive.indices.size(),
                "Could not decode triangle indices.");
    } else {
        primitive.indices.resize(primitive.vertices.size());
        std::iota(primitive.indices.begin(), primitive.indices.end(), std::uint32_t{0});
    }
    require(!primitive.indices.empty() && primitive.indices.size() % 3 == 0, "Incomplete triangle data.");
    for (const auto index : primitive.indices) {
        require(index < primitive.vertices.size(), "A triangle index is outside the vertex array.");
    }
}

void load_primitives(const cgltf_data& data, Asset& asset)
{
    for (const auto index : asset.scene_order) {
        const auto& node = data.nodes[index];
        if (!node.mesh) {
            continue;
        }
        for (std::size_t part = 0; part < node.mesh->primitives_count; ++part) {
            const auto& input = node.mesh->primitives[part];
            require(input.type == cgltf_primitive_type_triangles && input.targets_count == 0,
                    "Only triangle primitives without morph targets are supported.");
            Primitive primitive;
            primitive.node = index;
            primitive.skinned = node.skin != nullptr;
            if (input.material && input.material->has_pbr_metallic_roughness) {
                const auto& material = input.material->pbr_metallic_roughness;
                primitive.color = glm::make_vec4(material.base_color_factor);
                const auto& base_color = material.base_color_texture;
                if (base_color.texture) {
                    require(base_color.texture->image && base_color.texcoord == 0,
                            "The base color texture needs an embedded image and TEXCOORD_0.");
                    primitive.image = cgltf_image_index(&data, base_color.texture->image);
                }
            }
            load_vertices(input, asset.skin.joints.size(), primitive);
            load_indices(input.indices, primitive);
            asset.primitives.push_back(std::move(primitive));
        }
    }
}

Target target_type(cgltf_animation_path_type path)
{
    switch (path) {
    case cgltf_animation_path_type_translation: return Target::translation;
    case cgltf_animation_path_type_rotation: return Target::rotation;
    case cgltf_animation_path_type_scale: return Target::scale;
    default: throw std::runtime_error("Only translation, rotation and scale animation channels are supported.");
    }
}

Channel load_channel(const cgltf_data& data, const cgltf_animation_channel& source)
{
    const auto& sampler = *source.sampler;
    require(sampler.interpolation == cgltf_interpolation_type_linear ||
                sampler.interpolation == cgltf_interpolation_type_step,
            "The active scene contains a clip with an unsupported interpolation mode. Use LINEAR or STEP.");
    Channel channel;
    channel.node = cgltf_node_index(&data, source.target_node);
    channel.target = target_type(source.target_path);
    channel.interpolation = sampler.interpolation == cgltf_interpolation_type_step
                                ? Interpolation::step : Interpolation::linear;

    const auto input = unpack(sampler.input, cgltf_type_scalar, "Invalid keyframe timestamps.");
    require(input.front() >= 0.0f &&
                std::adjacent_find(input.begin(), input.end(), std::greater_equal<float>{}) == input.end(),
            "Keyframe times must be non-negative and strictly increasing.");
    channel.times.assign(input.begin(), input.end());

    const bool rotations = channel.target == Target::rotation;
    const auto output = unpack(sampler.output, rotations ? cgltf_type_vec4 : cgltf_type_vec3,
                               "Invalid keyframe values.");
    const std::size_t width = rotations ? 4 : 3;
    require(output.size() / width == channel.times.size(), "Keyframe times and values have different counts.");
    channel.values.reserve(channel.times.size());
    for (std::size_t index = 0; index < channel.times.size(); ++index) {
        const auto* value = output.data() + index * width;
        if (rotations) {
            const auto rotation = rotation_from(value);
            channel.values.emplace_back(rotation.x, rotation.y, rotation.z, rotation.w);
        } else {
            channel.values.emplace_back(value[0], value[1], value[2], 0.0);
        }
    }
    return channel;
}

void load_clips(const cgltf_data& data, const std::vector<bool>& active, Asset& asset)
{
    for (std::size_t index = 0; index < data.animations_count; ++index) {
        const auto& animation = data.animations[index];
        Clip clip;
        clip.name = animation.name && *animation.name ? animation.name : "Clip " + std::to_string(index + 1);
        for (std::size_t track = 0; track < animation.channels_count; ++track) {
            const auto& channel = animation.channels[track];
            if (channel.target_node && active[cgltf_node_index(&data, channel.target_node)]) {
                auto decoded = load_channel(data, channel);
                clip.duration = std::max(clip.duration, decoded.times.back());
                clip.channels.push_back(std::move(decoded));
            }
        }
        if (!clip.channels.empty()) {
            asset.clips.push_back(std::move(clip));
        }
    }
    require(!asset.clips.empty(), "The active scene contains no animation clips.");
}

} // namespace

Asset load_glb(const std::filesystem::path& file)
{
    auto bytes = read_bytes(file);
    cgltf_options options{};
    options.type = cgltf_file_type_glb;
    cgltf_data* raw = nullptr;
    require(cgltf_parse(&options, bytes.data(), bytes.size(), &raw) == cgltf_result_success,
            "Could not parse the file as a glTF 2.0 GLB.");
    const std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(raw, cgltf_free);
    require(data->asset.version && std::string_view(data->asset.version) == "2.0", "Only glTF 2.0 is supported.");
    if (data->extensions_required_count != 0) {
        throw std::runtime_error(std::string("Unsupported required extension: ") + data->extensions_required[0]);
    }
    require(data->buffers_count == 1 && !data->buffers[0].uri, "The GLB must have one embedded binary buffer.");
    require(cgltf_load_buffers(&options, data.get(), nullptr) == cgltf_result_success, "Could not load the GLB buffer.");
    require(cgltf_validate(data.get()) == cgltf_result_success, "The GLB contains invalid glTF data.");

    Asset asset;
    load_nodes(*data, asset);
    const auto active = select_scene(*data, asset);
    load_skin(*data, active, asset);
    load_images(*data, asset);
    load_primitives(*data, asset);
    load_clips(*data, active, asset);
    return asset;
}

} // namespace inspector
