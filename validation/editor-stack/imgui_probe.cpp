#include "session.hpp"
#include <imgui.h>
#include <cstdio>

int main() {
    Session editor;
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
    int vertices = 0;
    int framePosition = 84;
    for (int frame = 0; frame < 5; ++frame) {
        if (frame == 2) io.AddMousePosEvent(click.x, click.y);
        if (frame == 3) io.AddMouseButtonEvent(0, true);
        if (frame == 4) io.AddMouseButtonEvent(0, false);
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
        click = ImGui::GetItemRectMin();
        click.x += 8;
        click.y += 8;
        ImGui::SliderInt("Frame", &framePosition, 0, 300);
        ImGui::End();
        ImGui::Render();
        vertices = ImGui::GetDrawData()->TotalVtxCount;
    }
    std::printf("ImGui %s, vertices=%d count=%d\n", IMGUI_VERSION, vertices, editor.layer.count);
    ImGui::DestroyContext();
    return vertices > 0 && editor.verify() ? 0 : 1;
}
