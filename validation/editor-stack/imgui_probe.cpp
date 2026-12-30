#include "session.hpp"
#include <imgui.h>
#include <cstdio>

int main(int argc, char** argv) {
    Session editor;
    const char* path = "imgui.layer";
    const bool restore = argc == 2 && std::string(argv[1]) == "--restore";
    if (restore && !editor.restore(path)) return 2;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.DisplaySize = {1000, 700};
    unsigned char* pixels;
    int w, h;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    ImVec2 click;
    bool historyOk = restore;
    int vertices = 0;
    int framePosition = 84;
    for (int frame = 0; frame < 9; ++frame) {
        if (!restore && (frame == 2 || frame == 6)) io.AddMousePosEvent(click.x, click.y);
        if (!restore && (frame == 3 || frame == 7)) io.AddMouseButtonEvent(0, true);
        if (!restore && (frame == 4 || frame == 8)) io.AddMouseButtonEvent(0, false);
        ImGui::NewFrame();
        const auto dock = ImGui::DockSpaceOverViewport();
        ImGui::SetNextWindowDockID(dock, ImGuiCond_Once);
        ImGui::Begin("Inspector");
        auto value = editor.layer;
        if (ImGui::InputInt("Count", &value.count, 0)) editor.apply(value);
        if (ImGui::Button("Half")) {
            value.count /= 2;
            editor.apply(value);
        }
        if (frame == 4 && !restore) {
            Session history = editor;
            historyOk = history.verify();
        }
        if (frame < 5) click = ImGui::GetItemRectMin();
        if (ImGui::Button("Size and color")) {
            value.size = 20;
            value.color = 0xffcc55;
            editor.apply(value);
        }
        if (frame >= 5) click = ImGui::GetItemRectMin();
        ImGui::Text("Size %d Color %06x", value.size, value.color);
        click.x += 8;
        click.y += 8;
        ImGui::SliderInt("Frame", &framePosition, 0, 300);
        ImGui::End();
        ImGui::Render();
        vertices = ImGui::GetDrawData()->TotalVtxCount;
    }
    std::printf("ImGui %s, vertices=%d count=%d\n", IMGUI_VERSION, vertices, editor.layer.count);
    ImGui::DestroyContext();
    return historyOk && vertices > 0 && framePosition == 84 &&
        editor.layer == Layer{64, 20, 0xffcc55} && (restore || editor.save(path)) ? 0 : 1;
}
