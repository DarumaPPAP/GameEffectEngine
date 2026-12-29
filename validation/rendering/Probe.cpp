#include "Measurement.h"
#include <utility>
#include "Graphics/GraphicsEngine/interface/ShaderResourceVariable.h"
#include "Graphics/GraphicsEngine/interface/TextureView.h"
#include "Graphics/GraphicsEngine/interface/BufferView.h"
#include "Simulation.h"
#include "Common/interface/RefCntAutoPtr.hpp"
#include "Graphics/GraphicsEngine/interface/Buffer.h"
#include "Graphics/GraphicsEngine/interface/PipelineState.h"
#include "Graphics/GraphicsEngine/interface/ShaderResourceBinding.h"
#include "Graphics/GraphicsEngine/interface/Texture.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

namespace GEE::Rendering
{
    using namespace Diligent;

    namespace
    {
        constexpr Uint32 Capacity = 100000;
        constexpr Uint32 Stride = 32;
        constexpr Uint32 GroupSize = 256;
        constexpr Uint32 GroupCapacity = (Capacity + GroupSize - 1) / GroupSize;
        constexpr RESOURCE_STATE_TRANSITION_MODE Transition = RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
        constexpr TEXTURE_FORMAT Format = TEX_FORMAT_RGBA32_FLOAT;
        using FColor = std::array<float, 4>;
        using FParameters = std::array<Uint32, 12>;

        // 構造体のパディングに依存しないよう32ビット単位で転送する。
        void Upload(IDeviceContext* Context, IBuffer* Constants, FParameters Data, const FColor& Color)
        {
            for (std::size_t I = 0; I < Color.size(); ++I)
            {
                Data[8 + I] = std::bit_cast<Uint32>(Color[I]);
            }
            Context->UpdateBuffer(Constants, 0, sizeof(Data), Data.data(), Transition);
        }

        Core::FEffectDocument Fixture(Uint32 Count, bool bVariable, Uint32 Seed)
        {
            Core::FEffectDocument Document;
            Document.DocumentId.Value = "probe";
            Document.Name = "M2";
            Document.FramesPerSecond = 60;
            Document.DurationSeconds = 1;
            Document.Resolution = {320, 192};
            Document.Seed = Seed;
            Core::FEffectLayer& Layer = Document.Layers.emplace_back();
            Layer.LayerId.Value = "m";
            Layer.Name = "Burst";
            Layer.bIsVisible = true;
            Layer.StartTimeSeconds = 0.3;
            Layer.EndTimeSeconds = 1;
            Layer.Transform.Scale = {1, 1, 1};
            Layer.Surface.Color = {0.75, 0.25, 0.5};
            Layer.Surface.Emission = 1;
            Layer.Surface.Opacity = 1;
            Layer.Shape = Core::FPlaneShape{Core::EFacing::Camera, 1};
            Layer.Emission = Core::FBurstEmission{Count, Core::FPlaneRegion{{1.6, 1.2}},
                {bVariable ? 0.25 : 0.4, bVariable ? 0.5 : 0.4}, {0.5, 0.5}, Core::EDirection::Up, Core::EEmissionSpace::World};
            return Document;
        }

        struct FPass
        {
            RefCntAutoPtr<IPipelineState> State;
            RefCntAutoPtr<IShaderResourceBinding> Binding;

            bool Bind(SHADER_TYPE Stage, const char* Name, IDeviceObject* Object)
            {
                IShaderResourceVariable* Variable = State->GetStaticVariableByName(Stage, Name);
                if (!Variable || !Object)
                {
                    std::printf("Missing binding: %s\n", Name);
                    return false;
                }
                Variable->Set(Object);
                return true;
            }

            void Use(IDeviceContext* Context)
            {
                Context->SetPipelineState(State);
                if (!Binding)
                {
                    State->CreateShaderResourceBinding(&Binding, true);
                }
                Context->CommitShaderResources(Binding, Transition);
            }
        };

        struct FPrograms
        {
            IRenderDevice* Device;
            const char* Source;

            RefCntAutoPtr<IShader> Shader(const char* Entry, SHADER_TYPE Type) const
            {
                ShaderCreateInfo Info;
                Info.Desc.Name = Entry;
                Info.Desc.ShaderType = Type;
                Info.EntryPoint = Entry;
                Info.SourceLanguage = SHADER_SOURCE_LANGUAGE_HLSL;
                Info.Source = Source;
                const ShaderMacro ComputeMacro{"GEE_COMPUTE", "1"};
                if (Type == SHADER_TYPE_COMPUTE)
                {
                    Info.Macros = ShaderMacroArray{&ComputeMacro, 1};
                }
                RefCntAutoPtr<IShader> Result;
                Device->CreateShader(Info, &Result);
                if (!Result)
                {
                    std::printf("Shader creation failed: %s\n", Entry);
                }
                return Result;
            }

            bool Compute(FPass& Pass, const char* Entry, IBuffer* Constants) const
            {
                RefCntAutoPtr<IShader> CS = Shader(Entry, SHADER_TYPE_COMPUTE);
                if (!CS)
                {
                    return false;
                }
                ComputePipelineStateCreateInfo Info;
                Info.PSODesc.Name = Entry;
                Info.PSODesc.PipelineType = PIPELINE_TYPE_COMPUTE;
                Info.pCS = CS;
                Device->CreateComputePipelineState(Info, &Pass.State);
                return Pass.State && Pass.Bind(SHADER_TYPE_COMPUTE, "Parameters", Constants);
            }

            bool Graphics(FPass& Pass, const char* Vertex, const char* Pixel, TEXTURE_FORMAT Target,
                          BLEND_FACTOR Destination = BLEND_FACTOR_ZERO, bool bDepth = false) const
            {
                RefCntAutoPtr<IShader> VS = Shader(Vertex, SHADER_TYPE_VERTEX);
                RefCntAutoPtr<IShader> PS = Shader(Pixel, SHADER_TYPE_PIXEL);
                if (!VS || !PS)
                {
                    return false;
                }
                GraphicsPipelineStateCreateInfo Info;
                Info.PSODesc.Name = Pixel;
                Info.PSODesc.PipelineType = PIPELINE_TYPE_GRAPHICS;
                Info.pVS = VS;
                Info.pPS = PS;
                GraphicsPipelineDesc& Desc = Info.GraphicsPipeline;
                Desc.NumRenderTargets = 1;
                Desc.RTVFormats[0] = Target;
                Desc.PrimitiveTopology = PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
                Desc.RasterizerDesc.CullMode = CULL_MODE_NONE;
                Desc.DepthStencilDesc.DepthEnable = bDepth;
                Desc.DepthStencilDesc.DepthWriteEnable = bDepth;
                Desc.DepthStencilDesc.DepthFunc = COMPARISON_FUNC_LESS;
                Desc.DSVFormat = bDepth ? TEX_FORMAT_D32_FLOAT : TEX_FORMAT_UNKNOWN;
                RenderTargetBlendDesc& Blend = Desc.BlendDesc.RenderTargets[0];
                Blend.BlendEnable = Destination != BLEND_FACTOR_ZERO;
                Blend.SrcBlend = BLEND_FACTOR_SRC_ALPHA;
                Blend.DestBlend = Destination;
                Blend.RenderTargetWriteMask = COLOR_MASK_RGB;
                Device->CreateGraphicsPipelineState(Info, &Pass.State);
                return Pass.State != nullptr;
            }
        };

        bool CompareParticles(const void* Data, const Simulation::FFrame& Expected, bool bOverflow)
        {
            const Uint32* Words = static_cast<const Uint32*>(Data);
            if (!Words || Words[0] != 4 || Words[1] != Expected.size() || Words[2] || Words[3] || Words[4] != Uint32(bOverflow))
            {
                std::printf("Indirect args mismatch: expected=%zu actual=%u overflow=%u\n",
                    Expected.size(), Words ? Words[1] : 0, Words ? Words[4] : 0);
                return false;
            }
            for (std::size_t I = 0; I < Expected.size(); ++I)
            {
                const Simulation::FElement& E = Expected[I];
                const Uint32* P = Words + 8 + I * (Stride / 4);
                const auto Close = [P](Uint32 Offset, double Value)
                {
                    return std::abs(std::bit_cast<float>(P[Offset]) - Value) <= 1e-6;
                };
                if (P[2] != E.Birth.Ordinal || P[3] != E.Birth.Time || !Close(0, E.Position[0]) ||
                    !Close(1, E.Position[1]) || !Close(4, E.Color[0]) || !Close(5, E.Color[1]) ||
                    !Close(6, E.Color[2]) || !Close(7, E.Opacity))
                {
                    std::printf("Mismatch at %zu: ordinal=%u expected=%lld\n", I, P[2], static_cast<long long>(E.Birth.Ordinal));
                    return false;
                }
            }
            return true;
        }
    }

    bool MeasureCpu(unsigned Samples)
    {
        using namespace Core;
        for (const std::string_view Case : {"burst", "variable", "rate", "follow", "depth1", "depth5", "depth10"})
        {
            FEffectDocument Document = Fixture(Capacity, Case == "variable", 42);
            auto& Emit = std::get<FBurstEmission>(Document.Layers.front().Emission);
            if (Case == "rate")
            {
                Document.Layers.front().Emission = FRateEmission{250000, Emit.Region, Emit.LifeSeconds,
                    Emit.SpeedMetersPerSecond, Emit.Direction, Emit.Space};
            }
            else if (Case == "follow")
            {
                Emit.Space = EEmissionSpace::Follow;
            }
            const int Depth = Case == "depth1" ? 1 : Case == "depth5" ? 5 : Case == "depth10" ? 10 : 0;
            for (int I = 0; I < Depth; ++I)
            {
                FEffectLayer Parent = Document.Layers.front();
                Parent.LayerId.Value = "parent" + std::to_string(I);
                Parent.ParentLayerId.reset();
                Parent.Emission = FBurstEmission{0, FPointRegion{}, {.4, .4}, {0, 0}, EDirection::Up, EEmissionSpace::World};
                Document.Layers.back().ParentLayerId = Parent.LayerId;
                Document.Layers.push_back(std::move(Parent));
            }
            const auto Cpu = Simulation::FSimulation::Compile(Document);
            if (!Cpu)
            {
                std::printf("CPU compile: %s\n", Cpu.error().Reason.c_str());
                return false;
            }
            Simulation::FFrame Frame;
            std::vector<double> Times;
            for (unsigned I = 0; I < Samples + 5; ++I)
            {
                const auto Start = FMeasurement::FClock::now();
                auto Result = Cpu->Evaluate(.699999999, Capacity, std::move(Frame));
                const auto End = FMeasurement::FClock::now();
                if (!Result || (Case != "variable" && Result->size() != Capacity))
                {
                    return false;
                }
                Frame = std::move(*Result);
                if (I >= 5)
                {
                    Times.push_back(std::chrono::duration<double, std::micro>(End - Start).count());
                }
            }
            std::printf("cpu_case=%s live=%zu frame_capacity_bytes=%zu\n", Case.data(), Frame.size(),
                        Frame.capacity() * sizeof(Simulation::FElement));
            PrintMetric("cpu", Case.data(), 699999999, "evaluate_us", Times);
        }
        return true;
    }

    bool Verify(IRenderDevice* Device, IDeviceContext* Context, ISwapChain* Chain, std::string_view Mode)
    {
        const Uint32 Width = Chain->GetDesc().Width;
        const Uint32 Height = Chain->GetDesc().Height;
        std::printf("surface=%ux%u\n", Width, Height);
        std::ifstream Input("Burst.hlsl");
        const std::string Source{std::istreambuf_iterator<char>(Input), std::istreambuf_iterator<char>()};
        if (Source.empty())
        {
            return false;
        }
        const FPrograms Programs{Device, Source.c_str()};
        const auto Buffer = [Device](const char* Name, Uint32 Size, BIND_FLAGS Flags, Uint32 Element = 0)
        {
            BufferDesc Desc;
            Desc.Name = Name;
            Desc.Size = Size;
            Desc.BindFlags = Flags;
            Desc.ElementByteStride = Element;
            if (Flags == BIND_NONE)
            {
                Desc.Usage = USAGE_STAGING;
                Desc.CPUAccessFlags = CPU_ACCESS_READ;
            }
            else if (Flags & BIND_UNORDERED_ACCESS)
            {
                Desc.Mode = Element ? BUFFER_MODE_STRUCTURED : BUFFER_MODE_RAW;
            }
            RefCntAutoPtr<IBuffer> Result;
            Device->CreateBuffer(Desc, nullptr, &Result);
            return Result;
        };
        const BIND_FLAGS Storage = BIND_SHADER_RESOURCE | BIND_UNORDERED_ACCESS;
        RefCntAutoPtr<IBuffer> Constants = Buffer("Parameters", sizeof(FParameters), BIND_UNIFORM_BUFFER);
        RefCntAutoPtr<IBuffer> Counts = Buffer("Counts", GroupCapacity * 4, Storage, 4);
        RefCntAutoPtr<IBuffer> Offsets = Buffer("Offsets", GroupCapacity * 4, Storage, 4);
        RefCntAutoPtr<IBuffer> Particles = Buffer("Particles", Capacity * Stride, Storage, Stride);
        RefCntAutoPtr<IBuffer> Args = Buffer("Arguments", 32, BIND_UNORDERED_ACCESS | BIND_INDIRECT_DRAW_ARGS);
        RefCntAutoPtr<IBuffer> Read = Buffer("Verification", 32 + Capacity * Stride, BIND_NONE);
        if (!Constants || !Counts || !Offsets || !Particles || !Args || !Read)
        {
            return false;
        }
        const auto Texture = [&](const char* Name, BIND_FLAGS Flags, TEXTURE_FORMAT PixelFormat = Format)
        {
            TextureDesc Desc;
            Desc.Name = Name;
            Desc.Type = RESOURCE_DIM_TEX_2D;
            Desc.Width = Width;
            Desc.Height = Height;
            Desc.Format = Flags == BIND_DEPTH_STENCIL ? TEX_FORMAT_D32_FLOAT : PixelFormat;
            Desc.BindFlags = Flags;
            if (Flags == BIND_NONE)
            {
                Desc.Usage = USAGE_STAGING;
                Desc.CPUAccessFlags = CPU_ACCESS_READ;
            }
            RefCntAutoPtr<ITexture> Result;
            Device->CreateTexture(Desc, nullptr, &Result);
            return Result;
        };
        RefCntAutoPtr<ITexture> Target = Texture("Linear", BIND_RENDER_TARGET | BIND_SHADER_RESOURCE);
        RefCntAutoPtr<ITexture> Depth = Texture("Depth", BIND_DEPTH_STENCIL);
        RefCntAutoPtr<ITexture> Pixels = Texture("Pixels", BIND_NONE);
        const TEXTURE_FORMAT BackFormat = Chain->GetDesc().ColorBufferFormat;
        if (BackFormat != TEX_FORMAT_BGRA8_UNORM_SRGB && BackFormat != TEX_FORMAT_RGBA8_UNORM_SRGB)
        {
            std::printf("Unexpected output format %u\n", unsigned(BackFormat));
            return false;
        }
        RefCntAutoPtr<ITexture> Encoded = Texture("sRGB", BIND_NONE, BackFormat);
        if (!Target || !Depth || !Pixels || !Encoded)
        {
            return false;
        }
        ITextureView* RT = Target->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
        ITextureView* DS = Depth->GetDefaultView(TEXTURE_VIEW_DEPTH_STENCIL);
        const FColor Black{0, 0, 0, 1};
        const auto Begin = [&](bool bDepth = false)
        {
            Context->SetRenderTargets(1, &RT, bDepth ? DS : nullptr, Transition);
            Context->ClearRenderTarget(RT, Black.data(), Transition);
        };
        const auto Draw = [&](FPass& Pass)
        {
            Pass.Use(Context);
            Context->Draw(DrawAttribs{4, DRAW_FLAG_NONE});
        };
        FPass Display;
        if (!Programs.Graphics(Display, "ScreenVS", "PresentPS", BackFormat) ||
            !Display.Bind(SHADER_TYPE_PIXEL, "Image", Target->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE)))
        {
            return false;
        }
        const auto Check = [&](FColor Expected, bool bCorners = false, Uint32 X = 0, Uint32 Y = 0)
        {
            Context->SetRenderTargets(0, nullptr, nullptr, Transition);
            Context->CopyTexture(CopyTextureAttribs{Target, Transition, Pixels, Transition});
            ITextureView* Back = Chain->GetCurrentBackBufferRTV();
            if (!Back)
            {
                return false;
            }
            Context->SetRenderTargets(1, &Back, nullptr, Transition);
            Draw(Display);
            Context->SetRenderTargets(0, nullptr, nullptr, Transition);
            Context->CopyTexture(CopyTextureAttribs{Back->GetTexture(), Transition, Encoded, Transition});
            Chain->Present(0);
            Context->WaitForIdle();
            MappedTextureSubresource Map{};
            Context->MapTextureSubresource(Pixels, 0, 0, MAP_READ, MAP_FLAG_DO_NOT_WAIT, nullptr, Map);
            if (!Map.pData)
            {
                return false;
            }
            MappedTextureSubresource DisplayMap{};
            Context->MapTextureSubresource(Encoded, 0, 0, MAP_READ, MAP_FLAG_DO_NOT_WAIT, nullptr, DisplayMap);
            if (!DisplayMap.pData)
            {
                Context->UnmapTextureSubresource(Pixels, 0, 0);
                return false;
            }
            const auto Match = [&](Uint32 Column, Uint32 Row, FColor Color)
            {
                FColor Actual{};
                std::memcpy(Actual.data(), static_cast<const char*>(Map.pData) + Row * Map.Stride + Column * sizeof(FColor), sizeof(FColor));
                if (Color != Actual)
                {
                    std::printf("Pixel %u,%u actual=(%g,%g,%g,%g)\n", Column, Row, Actual[0], Actual[1], Actual[2], Actual[3]);
                    return false;
                }
                // 検証色は線形値 0、1/4、1/2、3/4、1 のみ。sRGBの丸め差は1段階まで。
                constexpr int Codes[] = {0, 137, 188, 225, 255};
                const auto* Pixel = static_cast<const Uint8*>(DisplayMap.pData) + Row * DisplayMap.Stride + Column * 4;
                for (Uint32 I = 0; I < 3; ++I)
                {
                    const int Code = Codes[Uint32(Color[I] * 4)];
                    const int Value = Pixel[BackFormat == TEX_FORMAT_BGRA8_UNORM_SRGB ? 2 - I : I];
                    if (std::abs(Value - Code) > 1)
                    {
                        std::printf("sRGB %u,%u channel=%u expected=%d actual=%d\n", Column, Row, I, Code, Value);
                        return false;
                    }
                }
                return true;
            };
            bool bMatch = bCorners ?
                Match(1, 1, {0, 0, .25f, 1}) && Match(Width - 2, 1, {1, 0, .25f, 1}) &&
                Match(1, Height - 2, {0, 1, .25f, 1}) && Match(Width - 2, Height - 2, {1, 1, .25f, 1}) :
                Match(X, Y, Expected);
            if (!bCorners && Expected == Black)
            {
                for (Uint32 Row = 0; Row < Height && bMatch; ++Row)
                {
                    for (Uint32 Column = 0; Column < Width && bMatch; ++Column)
                    {
                        bMatch = Match(Column, Row, Black);
                    }
                }
            }
            Context->UnmapTextureSubresource(Encoded, 0, 0);
            Context->UnmapTextureSubresource(Pixels, 0, 0);
            return bMatch;
        };
        FPass Corners, Normal, Additive, DepthTest;
        if (!Programs.Graphics(Corners, "ScreenVS", "CornersPS", Format) ||
            !Programs.Graphics(Normal, "ScreenVS", "SolidPS", Format, BLEND_FACTOR_INV_SRC_ALPHA) ||
            !Normal.Bind(SHADER_TYPE_PIXEL, "Parameters", Constants) ||
            !Programs.Graphics(Additive, "ScreenVS", "SolidPS", Format, BLEND_FACTOR_ONE) ||
            !Additive.Bind(SHADER_TYPE_PIXEL, "Parameters", Constants) ||
            !Programs.Graphics(DepthTest, "ScreenVS", "SolidPS", Format, BLEND_FACTOR_ZERO, true) ||
            !DepthTest.Bind(SHADER_TYPE_PIXEL, "Parameters", Constants))
        {
            return false;
        }
        Begin();
        Draw(Corners);
        if (!Check(Black, true))
        {
            return false;
        }
        for (bool bAdd : {false, true})
        {
            Begin();
            Upload(Context, Constants, {}, {1, 0, 0, .5f});
            Draw(Normal);
            Upload(Context, Constants, {}, {0, 0, 1, .5f});
            Draw(bAdd ? Additive : Normal);
            if (!Check({bAdd ? .5f : .25f, 0, .5f, 1}))
            {
                return false;
            }
        }
        for (float Z : {.25f, 1.f})
        {
            Begin(true);
            Context->ClearDepthStencil(DS, CLEAR_DEPTH_FLAG, Z, 0, Transition);
            Draw(DepthTest);
            if (!Check(Z < .5f ? Black : FColor{0, 0, 1, 1}))
            {
                return false;
            }
        }
        std::puts("UV, normal, additive, depth passed");

        FPass CountPass, Prefix, Scatter, Burst, Order;
        if (!Programs.Compute(CountPass, "CountCS", Constants) ||
            !CountPass.Bind(SHADER_TYPE_COMPUTE, "Counts", Counts->GetDefaultView(BUFFER_VIEW_UNORDERED_ACCESS)) ||
            !Programs.Compute(Prefix, "PrefixCS", Constants) ||
            !Prefix.Bind(SHADER_TYPE_COMPUTE, "GroupCounts", Counts->GetDefaultView(BUFFER_VIEW_SHADER_RESOURCE)) ||
            !Prefix.Bind(SHADER_TYPE_COMPUTE, "Offsets", Offsets->GetDefaultView(BUFFER_VIEW_UNORDERED_ACCESS)) ||
            !Prefix.Bind(SHADER_TYPE_COMPUTE, "Arguments", Args->GetDefaultView(BUFFER_VIEW_UNORDERED_ACCESS)) ||
            !Programs.Compute(Scatter, "ScatterCS", Constants) ||
            !Scatter.Bind(SHADER_TYPE_COMPUTE, "GroupOffsets", Offsets->GetDefaultView(BUFFER_VIEW_SHADER_RESOURCE)) ||
            !Scatter.Bind(SHADER_TYPE_COMPUTE, "OutputParticles", Particles->GetDefaultView(BUFFER_VIEW_UNORDERED_ACCESS)) ||
            !Programs.Graphics(Order, "OrderVS", "ParticlePS", Format, BLEND_FACTOR_INV_SRC_ALPHA) ||
            !Order.Bind(SHADER_TYPE_VERTEX, "Particles", Particles->GetDefaultView(BUFFER_VIEW_SHADER_RESOURCE)) ||
            !Programs.Graphics(Burst, "BurstVS", "ParticlePS", Format, BLEND_FACTOR_INV_SRC_ALPHA) ||
            !Burst.Bind(SHADER_TYPE_VERTEX, "Particles", Particles->GetDefaultView(BUFFER_VIEW_SHADER_RESOURCE)))
        {
            return false;
        }
        // 検証と同じ PSO、資源遷移、間接引数を使い、計測中はステージングにコピーしない。
        using FTimer = FMeasurement;
        const auto Dispatch = [&](Uint32 Count, Uint32 Time, bool bVariable, Uint32 Seed, FTimer* Timer)
        {
            const Uint32 Groups = std::max(1u, (std::min(Count, Capacity) + GroupSize - 1) / GroupSize);
            if (Timer)
            {
                Timer->Begin(Context, FTimer::Upload);
            }
            Upload(Context, Constants, {Count, Time, 300000000, 400000000, Seed, Capacity, Uint32(bVariable), Groups},
                   {.75f, .25f, .5f, 1});
            if (Timer)
            {
                Timer->End(Context, FTimer::Upload);
            }
            const auto Run = [&](FPass& Pass, Uint32 Size, unsigned Index)
            {
                if (Timer)
                {
                    Timer->Begin(Context, Index);
                }
                Pass.Use(Context);
                Context->DispatchCompute(DispatchComputeAttribs{Size, 1, 1});
                if (Timer)
                {
                    Timer->End(Context, Index);
                }
            };
            Run(CountPass, Groups, FTimer::Count);
            Run(Prefix, 1, FTimer::Prefix);
            Run(Scatter, Groups, FTimer::Scatter);
        };
        const auto IndirectDraw = [&](bool bOrder)
        {
            (bOrder ? Order : Burst).Use(Context);
            DrawIndirectAttribs Indirect;
            Indirect.pAttribsBuffer = Args;
            Indirect.AttribsBufferStateTransitionMode = Transition;
            Context->DrawIndirect(Indirect);
        };
        const auto Test = [&](Uint32 Count, Uint32 Time, bool bVariable, bool bOrder = false)
        {
            const Uint32 Seed = bVariable ? 12345 : 42;
            const bool bOverflow = Count > Capacity;
            std::printf("layer=m count=%u ns=%u variable=%d overflow=%d\n", Count, Time, bVariable, bOverflow);
            const bool bCapture = Mode == "--capture" && bVariable;
            if (bCapture && !BeginCapture())
            {
                return false;
            }
            Dispatch(Count, Time, bVariable, Seed, nullptr);
            Begin();
            IndirectDraw(bOrder);
            if (bCapture)
            {
                Context->Flush();
                Context->WaitForIdle();
                if (!EndCapture())
                {
                    return false;
                }
            }
            const FColor Color{.75f, .25f, .5f, 1};
            // 描画命令の発行後に限り、参照評価と検証用コピーを行う。
            const auto Cpu = Simulation::FSimulation::Compile(Fixture(Count, bVariable, Seed));
            if (!Cpu)
            {
                std::printf("CPU fixture rejected: %s\n", Cpu.error().Reason.c_str());
                return false;
            }
            const auto Result = Cpu->Evaluate(Time * 1e-9, Capacity);
            if (Result.has_value() == bOverflow || (!Result && Result.error().Location != "m"))
            {
                return false;
            }
            const Simulation::FFrame Empty;
            const Simulation::FFrame& Expected = Result ? *Result : Empty;
            std::printf("reference=%zu\n", Expected.size());
            Context->CopyBuffer(Args, 0, Transition, Read, 0, 32, Transition);
            if (!Expected.empty())
            {
                Context->CopyBuffer(Particles, 0, Transition, Read, 32, Expected.size() * Stride, Transition);
                const auto& Position = Expected.front().Position;
                if (bOrder ? !Check({.25f, 0, .5f, 1}) :
                    !Check(Color, false, Uint32((1 + Position[0]) * Width / 2), Uint32((1 - Position[1]) * Height / 2)))
                {
                    return false;
                }
            }
            else if (!Check(Black))
            {
                return false;
            }
            void* Mapped = nullptr;
            Context->MapBuffer(Read, MAP_READ, MAP_FLAG_DO_NOT_WAIT, Mapped);
            const bool bMatches = CompareParticles(Mapped, Expected, bOverflow);
            if (Mapped)
            {
                Context->UnmapBuffer(Read, MAP_READ);
            }
            return bMatches;
        };
        for (Uint32 Count : {0u, 24u, 1000u, Capacity})
        {
            for (Uint32 Time : {290000000u, 300000000u, 660000000u, 700000000u, 300000000u})
            {
                if (!Test(Count, Time, false))
                {
                    return false;
                }
            }
        }
        if (!(Test(24, 299999999, false) && Test(24, 699999999, false) &&
            Test(Capacity, 675000000, true) && Test(Capacity + 1, 300000000, false) &&
            Test(2, 300000000, false, true) && Test(0, 300000000, false)))
        {
            return false;
        }
        if (Mode != "--measure" && Mode != "--quick")
        {
            return true;
        }
        const bool bQuick = Mode == "--quick";
        const unsigned Samples = bQuick ? 3 : 51;
        std::printf("timing=%s samples=%u warmup=5 particle_buffer=%u group_buffers=%u\n",
                    bQuick ? "smoke" : "hardware", Samples, Capacity * Stride, GroupCapacity * 8);
        if (!MeasureCpu(Samples))
        {
            return false;
        }
        struct FInstance
        {
            float X, Y;
            Uint32 Ordinal, Birth;
            FColor Color;
        };
        static_assert(sizeof(FInstance) == Stride && offsetof(FInstance, Color) == 16);
        std::vector<FInstance> Packed;
        Packed.reserve(Capacity);
        Simulation::FFrame Frame;
        bool bComplete = true;
        for (const Uint32 Time : {300000000u, 660000000u, 675000000u})
        {
            const bool bVariable = Time == 675000000;
            const Uint32 Seed = bVariable ? 12345 : 42;
            const auto Cpu = Simulation::FSimulation::Compile(Fixture(Capacity, bVariable, Seed));
            if (!Cpu)
            {
                return false;
            }
            FTimer Host(Device);
            FTimer Compute(Device);
            for (unsigned I = 0; I < Samples + 5; ++I)
            {
                for (unsigned Side = 0; Side < 2; ++Side)
                {
                    // 交互に先行経路を変える。両経路で描画先、時刻、色と頂点処理を共有。
                    const bool bCompute = (I + Side) % 2 != 0;
                    FTimer& Timer = bCompute ? Compute : Host;
                    const auto Start = FTimer::FClock::now();
                    if (!bCompute)
                    {
                        auto Result = Cpu->Evaluate(Time * 1e-9, Capacity, std::move(Frame));
                        if (!Result || Result->empty())
                        {
                            return false;
                        }
                        Frame = std::move(*Result);
                        Packed.clear();
                        for (const Simulation::FElement& E : Frame)
                        {
                            Packed.push_back({float(E.Position[0]), float(E.Position[1]), Uint32(E.Birth.Ordinal),
                                Uint32(E.Birth.Time), {float(E.Color[0]), float(E.Color[1]), float(E.Color[2]), float(E.Opacity)}});
                        }
                    }
                    const auto Prepared = FTimer::FClock::now();
                    const Uint32 Bytes = bCompute ? sizeof(FParameters) : Uint32(Packed.size() * Stride);
                    if (bCompute)
                    {
                        Dispatch(Capacity, Time, bVariable, Seed, &Timer);
                    }
                    else
                    {
                        Timer.Begin(Context, FTimer::Upload);
                        Context->UpdateBuffer(Particles, 0, Bytes, Packed.data(), Transition);
                        Timer.End(Context, FTimer::Upload);
                    }
                    Begin();
                    Timer.Begin(Context, FTimer::Draw);
                    if (bCompute)
                    {
                        IndirectDraw(false);
                    }
                    else
                    {
                        Burst.Use(Context);
                        Context->Draw(DrawAttribs{4, DRAW_FLAG_NONE, Uint32(Packed.size())});
                    }
                    Timer.End(Context, FTimer::Draw);
                    Context->SetRenderTargets(0, nullptr, nullptr, Transition);
                    Context->Flush();
                    Context->FinishFrame();
                    const auto Submitted = FTimer::FClock::now();
                    Context->WaitForIdle();
                    const auto Finished = FTimer::FClock::now();
                    Timer.Collect(bCompute, I >= 5);
                    if (I == 0)
                    {
                        const auto& P = Packed.front();
                        if (!Check(P.Color, false, Uint32((1 + P.X) * Width / 2), Uint32((1 - P.Y) * Height / 2)))
                        {
                            return false;
                        }
                    }
                    if (I >= 5)
                    {
                        using FUs = std::chrono::duration<double, std::micro>;
                        Timer.PrepareUs.push_back(FUs(Prepared - Start).count());
                        Timer.SubmitUs.push_back(FUs(Submitted - Prepared).count());
                        Timer.WaitUs.push_back(FUs(Finished - Submitted).count());
                        Timer.TotalUs.push_back(FUs(Finished - Start).count());
                        Timer.UploadBytes.push_back(Bytes);
                    }
                }
            }
            bComplete &= Host.Report(false, bVariable, Time, Samples);
            bComplete &= Compute.Report(true, bVariable, Time, Samples);
            std::printf("live=%zu cpu_frame_bytes=%zu cpu_pack_bytes=%zu\n", Frame.size(),
                        Frame.capacity() * sizeof(Simulation::FElement), Packed.capacity() * Stride);
        }
        return bComplete || bQuick;
    }
}
