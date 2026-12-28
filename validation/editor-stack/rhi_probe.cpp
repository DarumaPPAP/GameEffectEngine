#include "session.hpp"
#include <cstdio>
#include <string_view>
#include "Graphics/GraphicsEngineD3D11/interface/EngineFactoryD3D11.h"
#include "Graphics/GraphicsEngineD3D12/interface/EngineFactoryD3D12.h"
#include "Graphics/GraphicsEngineVulkan/interface/EngineFactoryVk.h"
#include "Common/interface/RefCntAutoPtr.hpp"

using namespace Diligent;

int main(int argc, char** argv) {
    // CIではGPUの有無とファクトリのリンク可否を区別する。
    auto* d11 = LoadAndGetEngineFactoryD3D11();
    auto* d12 = LoadAndGetEngineFactoryD3D12();
    auto* vk = LoadAndGetEngineFactoryVk();
    if (!d11 || !d12 || !vk) return 1;
    std::puts("Factories available: D3D11 D3D12 Vk");
    if (argc == 1) return 0;
    std::string_view api(argv[1]);
    RefCntAutoPtr<IRenderDevice> device;
    RefCntAutoPtr<IDeviceContext> context;
    if (api == "D3D11") {
        d11->CreateDeviceAndContextsD3D11(EngineD3D11CreateInfo{}, &device, &context);
    } else if (api == "D3D12") {
        if (!d12->LoadD3D12()) return 2;
        d12->CreateDeviceAndContextsD3D12(EngineD3D12CreateInfo{}, &device, &context);
    } else if (api == "Vulkan") {
        vk->CreateDeviceAndContextsVk(EngineVkCreateInfo{}, &device, &context);
    } else return 3;
    if (!device || !context) return 4;
    std::printf("Device created: %s\n", argv[1]);
    return 0;
}
