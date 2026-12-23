#pragma once

#include "imgui/imgui.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string_view>

namespace dkr::display {
// Operate only on the finalized output of passive overlays. No second ImGui
// frame, input dispatch, callback, frame clock, font atlas or GPU resource.
inline void pack_passive_hud(ImDrawData* data, float aspect, const ImDrawList* saving_only) {
    if (!data || !data->Valid || !(ImGui::GetIO().BackendFlags & ImGuiBackendFlags_RendererHasVtxOffset) ||
        data->DisplaySize.x <= 0.F || data->DisplaySize.y <= 0.F || !std::isfinite(aspect) || aspect <= 0.F)
        return;
    const float canvas = std::min(data->DisplaySize.x, data->DisplaySize.y * aspect);
    const float origin = data->DisplayPos.x + (data->DisplaySize.x - canvas) * .5F;
    const float half = canvas * .5F;
    const auto x = [&](float value) {
        return origin + (value - data->DisplayPos.x) * half / data->DisplaySize.x;
    };
    for (int i = 0; i < data->CmdListsCount; ++i) {
        auto* list = data->CmdLists[i];
        const std::string_view owner = list->_OwnerName ? list->_OwnerName : "";
        if (owner != "Time Trial HUD" && owner != "##dkr-r-fps-overlay" &&
            owner != "Pinned achievement##dkr" && owner != "Achievement unlocked##dkr-toast" &&
            owner != "##dkr-r-controller-input-overlay" && list != saving_only)
            continue;
        const int nv = list->VtxBuffer.Size, ni = list->IdxBuffer.Size, nc = list->CmdBuffer.Size;
        if (!nv || !ni || !nc || nv > 1000000 || ni > 3000000 || nc > 10000 ||
            std::any_of(list->CmdBuffer.begin(), list->CmdBuffer.end(),
                        [](const ImDrawCmd& cmd) { return cmd.UserCallback != nullptr; }))
            continue;
        // The DX12 and Vulkan backends honor VtxOffset. Copy 16-bit indices
        // verbatim and offset the base vertices instead of overflowing them.
        list->VtxBuffer.resize(nv * 2);
        list->IdxBuffer.resize(ni * 2);
        list->CmdBuffer.resize(nc * 2);
        std::memcpy(list->IdxBuffer.Data + ni, list->IdxBuffer.Data, std::size_t(ni) * sizeof(ImDrawIdx));
        for (int j = 0; j < nv; ++j) {
            auto& left = list->VtxBuffer[j];
            left.pos.x = x(left.pos.x);
            auto& right = list->VtxBuffer[nv + j];
            right = left;
            right.pos.x += half;
        }
        for (int j = 0; j < nc; ++j) {
            auto& left = list->CmdBuffer[j];
            left.ClipRect.x = std::clamp(x(left.ClipRect.x), origin, origin + half);
            left.ClipRect.z = std::clamp(x(left.ClipRect.z), origin, origin + half);
            auto& right = list->CmdBuffer[nc + j];
            right = left;
            right.ClipRect.x += half;
            right.ClipRect.z += half;
            right.VtxOffset += unsigned(nv);
            right.IdxOffset += unsigned(ni);
        }
        list->_VtxWritePtr = list->VtxBuffer.Data + list->VtxBuffer.Size;
        list->_IdxWritePtr = list->IdxBuffer.Data + list->IdxBuffer.Size;
        data->TotalVtxCount += nv;
        data->TotalIdxCount += ni;
    }
}
} // namespace dkr::display
