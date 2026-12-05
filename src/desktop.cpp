#include "desktop.h"

#include <algorithm>
#include <array>
#include <exception>
#include <utility>

#include <windows.h>
#include <commdlg.h>

#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <imgui.h>

namespace inspector {
namespace {

const glm::vec4 skeleton_a(0.38f, 0.88f, 0.82f, 1.0f);
const glm::vec4 skeleton_b(1.0f, 0.72f, 0.36f, 1.0f);

std::filesystem::path choose_glb(GLFWwindow* window)
{
    std::array<wchar_t, 32768> filename{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = glfwGetWin32Window(window);
    dialog.lpstrFilter = L"glTF binary (*.glb)\0*.glb\0";
    dialog.lpstrFile = filename.data();
    dialog.nMaxFile = static_cast<DWORD>(filename.size());
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (GetOpenFileNameW(&dialog)) {
        return std::filesystem::path(filename.data());
    }
    return {};
}

} // namespace

Desktop::Slot::Slot(const std::filesystem::path& file)
    : filename(file.filename().u8string()), asset(load_glb(file)), textures(asset)
{
}

bool Desktop::open(Side side, const std::filesystem::path& file)
{
    if (side == Side::b && !a_) {
        error_ = "Open the baseline export in A first.";
        return false;
    }
    try {
        auto next = std::make_unique<Slot>(file);
        if (side == Side::a) {
            a_ = std::move(next);
        } else {
            b_ = std::move(next);
        }
        error_.clear();
        select_matching_clip();
        match_slots();
        seek(0.0);
        frame_camera();
        return true;
    } catch (const std::exception& error) {
        error_ = file.filename().u8string() + "  " + error.what();
        return false;
    }
}

double Desktop::end_time() const
{
    if (!a_) {
        return 0.0;
    }
    return b_ ? std::min(a_->clip().duration, b_->clip().duration) : a_->clip().duration;
}

void Desktop::seek(double time)
{
    time_ = std::clamp(time, 0.0, end_time());
    playing_ = false;
}

void Desktop::clear_scan()
{
    first_.reset();
    selected_.reset();
    scan_error_.clear();
    scanned_ = false;
    scroll_to_joint_ = false;
}

void Desktop::select_matching_clip()
{
    if (!a_ || !b_) {
        return;
    }
    std::optional<std::size_t> match;
    for (std::size_t index = 0; index < b_->asset.clips.size(); ++index) {
        if (b_->asset.clips[index].name == a_->clip().name) {
            if (match) {
                return;
            }
            match = index;
        }
    }
    if (match) {
        b_->clip_index = *match;
    }
}

void Desktop::match_slots()
{
    clear_scan();
    pairs_.clear();
    match_error_.clear();
    if (a_ && b_) {
        try {
            pairs_ = match_joints(a_->asset, b_->asset);
        } catch (const std::exception& error) {
            match_error_ = error.what();
        }
    }
}

bool Desktop::scan()
{
    if (pairs_.empty()) {
        return false;
    }
    clear_scan();
    try {
        first_ = first_difference(a_->asset, a_->clip(), b_->asset, b_->clip(), pairs_);
        scanned_ = true;
        jump_to_first();
        return true;
    } catch (const std::exception& error) {
        scan_error_ = error.what();
        return false;
    }
}

void Desktop::jump_to_first()
{
    if (first_) {
        seek(first_->time);
        selected_ = first_->rows.front();
        scroll_to_joint_ = true;
    }
}

std::vector<ViewLayer> Desktop::view_layers(const Pose* a, const Pose* b) const
{
    const JointPair* selection = selected_ ? &pairs_[*selected_] : nullptr;
    std::vector<ViewLayer> layers;
    if (a) {
        layers.push_back({a_->asset, *a, a_->textures, skeleton_a, show_surface_ && !mesh_b_,
                          skeleton_a_, selection ? selection->a : no_node});
    }
    if (b) {
        layers.push_back({b_->asset, *b, b_->textures, skeleton_b, show_surface_ && mesh_b_,
                          skeleton_b_, selection ? selection->b : no_node, 5.0f});
    }
    return layers;
}

void Desktop::frame_camera()
{
    if (a_) {
        const auto a = evaluate_pose(a_->asset, a_->clip(), time_);
        std::optional<Pose> b;
        if (b_) {
            b = evaluate_pose(b_->asset, b_->clip(), time_);
        }
        camera_.frame(view_layers(&a, b ? &*b : nullptr));
    }
}

void Desktop::draw_viewport(float width, float height, const std::vector<ViewLayer>& layers)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const ImVec2 size(std::max(1.0f, width), std::max(1.0f, height));
    ImGui::InvisibleButton("##orbit-viewport", size);
    const auto& io = ImGui::GetIO();
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        camera_.orbit(io.MouseDelta.x, io.MouseDelta.y);
    }
    if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f) {
        camera_.zoom(io.MouseWheel);
    }

    const auto pixels_w = std::max(1, static_cast<int>(size.x * io.DisplayFramebufferScale.x));
    const auto pixels_h = std::max(1, static_cast<int>(size.y * io.DisplayFramebufferScale.y));
    const auto texture = viewport_.draw(pixels_w, pixels_h, camera_, layers);
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddImage(static_cast<ImTextureID>(texture), start, {start.x + size.x, start.y + size.y}, {0, 1}, {1, 0});
    draw->AddRect(start, {start.x + size.x, start.y + size.y}, ImGui::GetColorU32(ImGuiCol_Border));
    if (!a_) {
        const char* hint = "Open a GLB in A to view its animation";
        const auto text = ImGui::CalcTextSize(hint);
        draw->AddText({start.x + (size.x - text.x) * 0.5f, start.y + 0.27f * size.y},
                      ImGui::GetColorU32(ImGuiCol_Text), hint);
    }
    draw->AddText({start.x + 12.0f, start.y + size.y - 25.0f}, IM_COL32(155, 176, 198, 255),
                  "Drag to orbit   |   Scroll to zoom");
}

void Desktop::draw(GLFWwindow* window, double elapsed)
{
    if (playing_) {
        const double end = end_time();
        time_ = std::min(time_ + elapsed, end);
        playing_ = time_ < end;
    }
    const auto* area = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(area->WorkPos);
    ImGui::SetNextWindowSize(area->WorkSize);
    constexpr auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("Inspector", nullptr, flags);
    if (ImGui::Button("Open A...")) {
        const auto file = choose_glb(window);
        if (!file.empty()) {
            open(Side::a, file);
        }
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!a_);
    if (ImGui::Button("Open B...")) {
        const auto file = choose_glb(window);
        if (!file.empty()) {
            open(Side::b, file);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Frame camera")) {
        frame_camera();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(pairs_.empty());
    if (ImGui::Button("Find first difference")) {
        scan();
    }
    ImGui::EndDisabled();
    if (first_) {
        ImGui::SameLine();
        if (ImGui::Button("Jump to first")) {
            jump_to_first();
        }
    }
    if (!error_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.54f, 0.49f, 1.0f));
        ImGui::TextWrapped("%s", error_.c_str());
        ImGui::PopStyleColor();
    }

    const auto available = ImGui::GetContentRegionAvail();
    const auto height = std::max(100.0f, available.y - 74.0f);
    const auto details_width = std::clamp(available.x * 0.32f, 292.0f, 425.0f);
    const auto gap = ImGui::GetStyle().ItemSpacing;
    const auto view_width = available.x - details_width - gap.x;
    const auto start = ImGui::GetCursorScreenPos();

    // Process timeline and clip controls before sampling either pose for this frame.
    ImGui::SetCursorScreenPos({start.x, start.y + height + gap.y});
    draw_timeline();

    ImGui::SetCursorScreenPos({start.x + view_width + gap.x, start.y});
    ImGui::BeginChild("Exports", {details_width, height}, ImGuiChildFlags_Borders);
    draw_slots();
    std::optional<Pose> pose_a;
    std::optional<Pose> pose_b;
    if (a_) {
        pose_a = evaluate_pose(a_->asset, a_->clip(), time_);
    }
    if (b_) {
        pose_b = evaluate_pose(b_->asset, b_->clip(), time_);
        draw_comparison(*pose_a, *pose_b);
    }
    ImGui::EndChild();

    ImGui::SetCursorScreenPos(start);
    draw_viewport(view_width, height, view_layers(pose_a ? &*pose_a : nullptr, pose_b ? &*pose_b : nullptr));
    ImGui::End();
}

void style_desktop()
{
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    std::array<wchar_t, MAX_PATH> windows_directory{};
    if (GetWindowsDirectoryW(windows_directory.data(), static_cast<UINT>(windows_directory.size()))) {
        const auto path = std::filesystem::path(windows_directory.data()) / "Fonts" / "segoeui.ttf";
        std::error_code error;
        if (std::filesystem::is_regular_file(path, error)) {
            io.Fonts->AddFontFromFileTTF(path.u8string().c_str(), 17.0f);
        }
    }

    ImGui::StyleColorsDark();
    auto& style = ImGui::GetStyle();
    style.WindowPadding = {16.0f, 14.0f};
    style.FramePadding = {10.0f, 6.0f};
    style.ItemSpacing = {9.0f, 8.0f};
    style.FrameRounding = 4.0f;
    style.ChildRounding = 4.0f;
    style.GrabRounding = 3.0f;
    style.Colors[ImGuiCol_WindowBg] = {0.07f, 0.09f, 0.12f, 1.0f};
    style.Colors[ImGuiCol_ChildBg] = {0.10f, 0.13f, 0.17f, 1.0f};
    style.Colors[ImGuiCol_Border] = {0.21f, 0.27f, 0.34f, 1.0f};
    style.Colors[ImGuiCol_Text] = {0.89f, 0.93f, 0.98f, 1.0f};
    style.Colors[ImGuiCol_TextDisabled] = {0.59f, 0.66f, 0.74f, 1.0f};
    style.Colors[ImGuiCol_Button] = {0.15f, 0.23f, 0.30f, 1.0f};
    style.Colors[ImGuiCol_ButtonHovered] = {0.18f, 0.34f, 0.39f, 1.0f};
    style.Colors[ImGuiCol_ButtonActive] = {0.18f, 0.42f, 0.43f, 1.0f};
    style.Colors[ImGuiCol_FrameBg] = {0.15f, 0.21f, 0.28f, 1.0f};
    style.Colors[ImGuiCol_FrameBgHovered] = {0.19f, 0.28f, 0.36f, 1.0f};
    style.Colors[ImGuiCol_SliderGrab] = {0.37f, 0.78f, 0.74f, 1.0f};
    style.Colors[ImGuiCol_SliderGrabActive] = {0.48f, 0.92f, 0.85f, 1.0f};
    style.Colors[ImGuiCol_CheckMark] = style.Colors[ImGuiCol_SliderGrab];
}

} // namespace inspector
