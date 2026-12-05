#include "desktop.h"

#include <algorithm>
#include <cmath>
#include <exception>

#include <imgui.h>

namespace inspector {
namespace {

const ImVec4 mint(0.38f, 0.88f, 0.82f, 1.0f);
const ImVec4 amber(1.0f, 0.72f, 0.36f, 1.0f);
const ImVec4 error_red(1.0f, 0.54f, 0.49f, 1.0f);

} // namespace

void Desktop::draw_slot(Slot& slot, Side side)
{
    const bool baseline = side == Side::a;
    ImGui::PushID(baseline ? "a" : "b");
    ImGui::TextColored(baseline ? mint : amber, baseline ? "A  Baseline" : "B  Comparison");
    ImGui::TextWrapped("%s", slot.filename.c_str());
    ImGui::TextDisabled("%zu joints  /  %.3f s", slot.asset.skin.joints.size(), slot.clip().duration);
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("##clip", slot.clip().name.c_str())) {
        for (std::size_t index = 0; index < slot.asset.clips.size(); ++index) {
            ImGui::PushID(static_cast<int>(index));
            if (ImGui::Selectable(slot.asset.clips[index].name.c_str(), slot.clip_index == index)) {
                slot.clip_index = index;
                if (baseline) {
                    select_matching_clip();
                }
                clear_scan();
                seek(0.0);
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::PopID();
}

void Desktop::draw_slots()
{
    if (!a_) {
        ImGui::TextWrapped("Choose a binary glTF export with a skin and at least one animation clip.");
        return;
    }
    draw_slot(*a_, Side::a);
    if (b_) {
        ImGui::Spacing();
        if (ImGui::SmallButton("Clear B")) {
            b_.reset();
            mesh_b_ = false;
            match_slots();
            error_.clear();
        } else {
            draw_slot(*b_, Side::b);
        }
    }

    ImGui::Separator();
    ImGui::Checkbox("Mesh", &show_surface_);
    ImGui::SameLine();
    ImGui::Checkbox("Skeleton A", &skeleton_a_);
    if (b_) {
        ImGui::SameLine();
        ImGui::Checkbox("Skeleton B", &skeleton_b_);
        ImGui::BeginDisabled(!show_surface_);
        if (ImGui::RadioButton("Show mesh A", !mesh_b_)) {
            mesh_b_ = false;
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("Show mesh B", mesh_b_)) {
            mesh_b_ = true;
        }
        ImGui::EndDisabled();
    } else {
        ImGui::TextDisabled("Open a second export in B to compare poses.");
    }
}

void Desktop::draw_comparison(const Pose& a, const Pose& b)
{
    ImGui::Separator();
    if (!match_error_.empty() || !scan_error_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, error_red);
        ImGui::TextWrapped("%s", !match_error_.empty() ? match_error_.c_str() : scan_error_.c_str());
        ImGui::PopStyleColor();
        if (!match_error_.empty()) {
            return;
        }
    }
    if (first_) {
        ImGui::TextColored(amber, "First difference  %.3f s", first_->time);
    } else if (scanned_) {
        ImGui::TextColored(mint, "Within tolerance across sampled times");
    }
    ImGui::TextDisabled("Local joint deltas  /  %zu matched", pairs_.size());

    try {
        compare_pose(pairs_, a, b, deltas_);
    } catch (const std::exception& error) {
        ImGui::TextWrapped("%s", error.what());
        return;
    }

    constexpr auto flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerH;
    const float height = std::max(82.0f, ImGui::GetContentRegionAvail().y);
    if (ImGui::BeginTable("Joint deltas", 3, flags, {0, height})) {
        ImGui::TableSetupColumn("Joint", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Pos (mm)", ImGuiTableColumnFlags_WidthFixed, 68.0f);
        ImGui::TableSetupColumn("Rot (deg)", ImGuiTableColumnFlags_WidthFixed, 68.0f);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (std::size_t index = 0; index < pairs_.size(); ++index) {
            const auto& pair = pairs_[index];
            const auto& delta = deltas_[index];
            const bool flagged = exceeds_tolerance(delta);
            ImGui::PushID(static_cast<int>(index));
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            const auto label = ImGui::GetCursorScreenPos();
            if (ImGui::Selectable("##joint", selected_ == index, ImGuiSelectableFlags_SpanAllColumns,
                                  {0.0f, ImGui::GetTextLineHeight()})) {
                selected_ = index;
            }
            if (scroll_to_joint_ && selected_ == index) {
                ImGui::SetScrollHereY(0.5f);
                scroll_to_joint_ = false;
            }
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
                ImGui::SetTooltip("%s", pair.path.c_str());
            }
            ImGui::GetWindowDrawList()->AddText(label, ImGui::GetColorU32(ImGuiCol_Text), pair.path.c_str());
            ImGui::TableSetColumnIndex(1);
            if (flagged) {
                ImGui::PushStyleColor(ImGuiCol_Text, amber);
            }
            ImGui::Text("%.2f", delta.position_mm);
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%.2f", delta.rotation_degrees);
            if (flagged) {
                ImGui::PopStyleColor();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

void Desktop::draw_timeline()
{
    const double end = end_time();
    const double start = 0.0;
    ImGui::BeginDisabled(end <= 0.0);
    if (ImGui::Button(playing_ ? "Pause" : "Play", {68.0f, 0.0f})) {
        if (!playing_ && time_ >= end) {
            time_ = 0.0;
        }
        playing_ = !playing_;
    }
    ImGui::SameLine();
    if (ImGui::Button("-1/60 s")) {
        seek(time_ - 1.0 / samples_per_second);
    }
    ImGui::SameLine();
    if (ImGui::Button("+1/60 s")) {
        seek(time_ + 1.0 / samples_per_second);
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::SliderScalar("##time", ImGuiDataType_Double, &time_, &start, &end, "%.3f s",
                            ImGuiSliderFlags_AlwaysClamp)) {
        playing_ = false;
    }
    if (first_ && end > 0.0) {
        const auto low = ImGui::GetItemRectMin();
        const auto high = ImGui::GetItemRectMax();
        const auto x = low.x + 7.0f + (high.x - low.x - 14.0f) * static_cast<float>(first_->time / end);
        ImGui::GetWindowDrawList()->AddLine({x, low.y + 2.0f}, {x, high.y - 2.0f}, ImGui::GetColorU32(amber), 2.0f);
        if (ImGui::IsItemClicked() && std::abs(ImGui::GetIO().MousePos.x - x) < 6.0f) {
            jump_to_first();
        }
    }
    ImGui::EndDisabled();
    if (b_) {
        ImGui::TextDisabled("Shared timeline  /  %.3f s  /  Tolerances %.0f mm and %.1f deg",
                            end, position_tolerance_mm, rotation_tolerance_degrees);
    } else {
        ImGui::TextDisabled("Timeline  /  %.3f s total", end);
    }
}

} // namespace inspector
