#include "Probe.h"
#include "Graphics/GraphicsEngineD3D11/interface/EngineFactoryD3D11.h"
#include "Graphics/GraphicsEngineD3D12/interface/EngineFactoryD3D12.h"
#include "Graphics/GraphicsEngineVulkan/interface/EngineFactoryVk.h"
#include "Common/interface/RefCntAutoPtr.hpp"
#include <Windows.h>
#include <cstdio>
#include <string_view>

namespace GEE::Rendering
{
    using namespace Diligent;

    namespace
    {
        int Run(std::string_view Api, HWND Window, bool bHardwareOnly, std::string_view Mode)
        {
            RefCntAutoPtr<IRenderDevice> Device;
            RefCntAutoPtr<IDeviceContext> Context;
            RefCntAutoPtr<ISwapChain> Chain;
            SwapChainDesc Desc;
            Desc.Width = 320;
            Desc.Height = 192;
            Desc.DepthBufferFormat = TEX_FORMAT_UNKNOWN;
            Desc.Usage = SWAP_CHAIN_USAGE_RENDER_TARGET | SWAP_CHAIN_USAGE_COPY_SOURCE;
            Desc.ColorBufferFormat = TEX_FORMAT_BGRA8_UNORM_SRGB;
            const NativeWindow Target{Window};
            if (Api == "D3D11")
            {
                IEngineFactoryD3D11* Factory = LoadAndGetEngineFactoryD3D11();
                if (!Factory)
                {
                    return 2;
                }
                EngineD3D11CreateInfo Info;
                Info.Features.ComputeShaders = DEVICE_FEATURE_STATE_ENABLED;
                if (Mode == "--measure" || Mode == "--quick")
                {
                    Info.Features.DurationQueries = DEVICE_FEATURE_STATE_OPTIONAL;
                }
                Factory->CreateDeviceAndContextsD3D11(Info, &Device, &Context);
                if (Device && Context)
                {
                    Factory->CreateSwapChainD3D11(Device, Context, Desc, {}, Target, &Chain);
                }
            }
            else if (Api == "D3D12")
            {
                IEngineFactoryD3D12* Factory = LoadAndGetEngineFactoryD3D12();
                if (!Factory || !Factory->LoadD3D12())
                {
                    return 2;
                }
                EngineD3D12CreateInfo Info;
                Info.Features.ComputeShaders = DEVICE_FEATURE_STATE_ENABLED;
                if (Mode == "--measure" || Mode == "--quick")
                {
                    Info.Features.DurationQueries = DEVICE_FEATURE_STATE_OPTIONAL;
                }
                Factory->CreateDeviceAndContextsD3D12(Info, &Device, &Context);
                if (Device && Context)
                {
                    Factory->CreateSwapChainD3D12(Device, Context, Desc, {}, Target, &Chain);
                }
            }
            else if (Api == "Vulkan")
            {
                IEngineFactoryVk* Factory = LoadAndGetEngineFactoryVk();
                if (!Factory)
                {
                    return 2;
                }
                EngineVkCreateInfo Info;
                Info.Features.ComputeShaders = DEVICE_FEATURE_STATE_ENABLED;
                if (Mode == "--measure" || Mode == "--quick")
                {
                    Info.Features.DurationQueries = DEVICE_FEATURE_STATE_OPTIONAL;
                }
                Factory->CreateDeviceAndContextsVk(Info, &Device, &Context);
                if (Device && Context)
                {
                    Factory->CreateSwapChainVk(Device, Context, Desc, Target, &Chain);
                }
            }
            else
            {
                std::puts("Expected D3D11, D3D12 or Vulkan");
                return 1;
            }
            if (!Device || !Context || !Chain)
            {
                return 3;
            }
            const GraphicsAdapterInfo& Adapter = Device->GetAdapterInfo();
            // WARPが内蔵GPUとして報告される場合もある。CIは常にソフトウェア許可試験として扱う。
            const bool bBasic = std::string_view(Adapter.Description) == "Microsoft Basic Render Driver" ||
                (Adapter.VendorId == 0x1414 && Adapter.DeviceId == 0x008c);
            const bool bHardware = !bBasic && (Adapter.Type == ADAPTER_TYPE_DISCRETE || Adapter.Type == ADAPTER_TYPE_INTEGRATED);
            std::printf("adapter=%s type=%u vendor=%x device=%x hardware=%d hardwareOnly=%d\n",
                Adapter.Description, static_cast<unsigned>(Adapter.Type), Adapter.VendorId, Adapter.DeviceId, bHardware, bHardwareOnly);
            if (!(Adapter.DrawCommand.CapFlags & DRAW_COMMAND_CAP_FLAG_DRAW_INDIRECT))
            {
                std::puts("Indirect drawing unsupported");
                return 3;
            }
            if (bHardwareOnly && !bHardware)
            {
                return 4;
            }
            for (Uint32 Pass = 0; Pass < 2; ++Pass)
            {
                if (Pass == 1)
                {
                    Context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
                    Context->WaitForIdle();
                    SetWindowPos(Window, nullptr, 0, 0, 256, 160, SWP_NOMOVE | SWP_NOZORDER);
                    Chain->Resize(256, 160);
                    if (Chain->GetDesc().Width != 256 || Chain->GetDesc().Height != 160)
                    {
                        return 5;
                    }
                }
                if (!Verify(Device, Context, Chain, Pass == 0 ? Mode : std::string_view{}))
                {
                    return 6;
                }
            }
            Context->WaitForIdle();
            return 0;
        }
    }
}

int main(int Count, char** Args)
{
    const std::string_view Mode = Count >= 3 ? Args[2] : "";
    if (Count < 2 || Count > 3 || (!Mode.empty() && Mode != "--allow-software" &&
        Mode != "--capture" && Mode != "--measure" && Mode != "--quick"))
    {
        std::puts("Rendering.exe D3D11|D3D12|Vulkan [--measure|--capture|--allow-software|--quick]");
        return 1;
    }
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    SetProcessDPIAware();
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    HWND Window = CreateWindowW(L"STATIC", L"GameEffectEngine M2", WS_POPUP | WS_VISIBLE,
        40, 40, 320, 192, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!Window)
    {
        return 1;
    }
    std::printf("requested=%s\n", Args[1]);
    const int Result = GEE::Rendering::Run(Args[1], Window, Mode != "--quick" && Mode != "--allow-software", Mode);
    DestroyWindow(Window);
    std::printf("api=%s result=%d (2=loader 3=device/surface 4=hardware required 5=resize 6=verification)\n", Args[1], Result);
    return Result;
}
