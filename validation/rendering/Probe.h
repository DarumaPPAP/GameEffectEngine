#pragma once
#include "Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "Graphics/GraphicsEngine/interface/SwapChain.h"
#include <string_view>

namespace GEE::Rendering
{
    /** 画面とCPU参照を照合する。デバイスと表示先の所有者は呼出側。 */
    bool Verify(Diligent::IRenderDevice* Device, Diligent::IDeviceContext* Context, Diligent::ISwapChain* Chain, std::string_view Mode);
}
