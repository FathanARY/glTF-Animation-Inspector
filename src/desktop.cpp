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

ImVec4 color(const glm::vec4& value)
{
    return ImVec4(value.r, value.g, value.b, value.a);
}

} // namespace

Desktop::Slot::Slot(const std::filesystem::path& file)
    : filename(file.filename().u8string()), asset(load_glb(file)), textures(asset)
{
}

bool Desktop::open(const std::filesystem::path& file)
{
    try {
        auto next = std::make_unique<Slot>(file);
        slot_ = std::move(next);
        time_ = 0.0;
        playing_ = false;
        error_.clear();
        frame_camera();
        return true;
    } catch (const std::exception& error) {
        error_ = file.filename().u8string() + "  " + error.what();
        return false;
    }
}

void Desktop::frame_camera()
{
    if (slot_) {
        const auto pose = evaluate_pose(slot_->asset, slot_->clip(), time_);
        camera_.frame({{slot_->asset, pose, slot_->textures, skeleton_a}});
    }
}

void Desktop::draw_viewport(float width, float height)
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const ImVec2 size(std::max(1.0f, width), std::max(1.0f, height));
    ImGui::InvisibleButton("##orbit-viewport", size);
    const auto& io = ImGui::GetIO();
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        camera_.orbit(io.MouseDelta.x, io.MouseDelta.y);
    }
    if (ImGui::IsItemHovered()) {
        camera_.zoom(io.MouseWheel);
    }

    std::optional<Pose> pose;
    std::vector<ViewLayer> layers;
    if (slot_) {
        pose = evaluate_pose(slot_->asset, slot_->clip(), time_);
        layers.push_back({slot_->asset, *pose, slot_->textures, skeleton_a, show_surface_, show_skeleton_});
    }
    const auto pixels_w = std::max(1, static_cast<int>(size.x * io.DisplayFramebufferScale.x));
    const auto pixels_h = std::max(1, static_cast<int>(size.y * io.DisplayFramebufferScale.y));
    const auto texture = viewport_.draw(pixels_w, pixels_h, camera_, layers);
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddImage(static_cast<ImTextureID>(texture), start, {start.x + size.x, start.y + size.y}, {0, 1}, {1, 0});
    draw->AddRect(start, {start.x + size.x, start.y + size.y}, ImGui::GetColorU32(ImGuiCol_Border));
    if (!slot_) {
        const char* hint = "Open a GLB file to view its animation";
        const auto text = ImGui::CalcTextSize(hint);
        draw->AddText({start.x + (size.x - text.x) * 0.5f, start.y + 0.27f * size.y},
                      ImGui::GetColorU32(ImGuiCol_Text), hint);
    }
    draw->AddText({start.x + 12.0f, start.y + size.y - 25.0f}, IM_COL32(155, 176, 198, 255),
                  "Drag to orbit   |   Scroll to zoom");
}

void Desktop::draw_asset_details(float height)
{
    ImGui::BeginChild("Asset details", {0, height}, ImGuiChildFlags_Borders);
    if (slot_) {
        ImGui::TextColored(color(skeleton_a), "Active asset");
        ImGui::TextWrapped("%s", slot_->filename.c_str());
        ImGui::TextDisabled("%zu joints  /  %zu clips", slot_->asset.skin.joints.size(), slot_->asset.clips.size());
        ImGui::Spacing();
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::BeginCombo("##clip", slot_->clip().name.c_str())) {
            for (std::size_t index = 0; index < slot_->asset.clips.size(); ++index) {
                ImGui::PushID(static_cast<int>(index));
                if (ImGui::Selectable(slot_->asset.clips[index].name.c_str(), slot_->clip_index == index)) {
                    slot_->clip_index = index;
                    time_ = 0.0;
                    playing_ = false;
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        ImGui::Separator();
        ImGui::Checkbox("Mesh", &show_surface_);
        ImGui::Checkbox("Skeleton", &show_skeleton_);
    } else {
        ImGui::TextWrapped("Choose a binary glTF export with a skin and at least one animation clip.");
    }
    ImGui::EndChild();
}

void Desktop::draw_timeline()
{
    const double end = slot_ ? slot_->clip().duration : 0.0;
    const double start = 0.0;
    ImGui::BeginDisabled(end <= 0.0);
    if (ImGui::Button(playing_ ? "Pause" : "Play", {68.0f, 0.0f})) {
        playing_ = !playing_;
        if (playing_ && time_ >= end) {
            time_ = 0.0;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("-1/60 s")) {
        time_ = std::max(0.0, time_ - 1.0 / 60.0);
        playing_ = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("+1/60 s")) {
        time_ = std::min(end, time_ + 1.0 / 60.0);
        playing_ = false;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::SliderScalar("##time", ImGuiDataType_Double, &time_, &start, &end, "%.3f s",
                            ImGuiSliderFlags_AlwaysClamp)) {
        playing_ = false;
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled("Timeline  /  %.3f s total", end);
}

void Desktop::draw(GLFWwindow* window, double elapsed)
{
    if (slot_ && playing_) {
        const double end = slot_->clip().duration;
        time_ = std::min(time_ + elapsed, end);
        playing_ = time_ < end;
    }
    const auto* area = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(area->WorkPos);
    ImGui::SetNextWindowSize(area->WorkSize);
    constexpr auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("Inspector", nullptr, flags);
    if (ImGui::Button("Open GLB...")) {
        const auto file = choose_glb(window);
        if (!file.empty()) {
            open(file);
        }
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!slot_);
    if (ImGui::Button("Frame camera")) {
        frame_camera();
    }
    ImGui::EndDisabled();
    if (!error_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.54f, 0.49f, 1.0f));
        ImGui::TextWrapped("%s", error_.c_str());
        ImGui::PopStyleColor();
    }

    const auto available = ImGui::GetContentRegionAvail();
    const auto height = std::max(100.0f, available.y - 74.0f);
    const auto details_width = std::clamp(available.x * 0.28f, 240.0f, 390.0f);
    draw_viewport(available.x - details_width - ImGui::GetStyle().ItemSpacing.x, height);
    ImGui::SameLine();
    draw_asset_details(height);
    draw_timeline();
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
