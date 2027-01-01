#include "PreviewRenderer.h"
#include "Common/interface/RefCntAutoPtr.hpp"
#include "Graphics/GraphicsEngine/interface/Buffer.h"
#include "Graphics/GraphicsEngine/interface/PipelineState.h"
#include "Graphics/GraphicsEngine/interface/ShaderResourceBinding.h"
#include "Graphics/GraphicsEngine/interface/ShaderResourceVariable.h"
#include "Graphics/GraphicsEngine/interface/Texture.h"
#include "Graphics/GraphicsEngine/interface/TextureView.h"
#include "Graphics/GraphicsEngineD3D11/interface/EngineFactoryD3D11.h"
#include "Graphics/GraphicsEngineD3D12/interface/EngineFactoryD3D12.h"
#include "Graphics/GraphicsEngineVulkan/interface/EngineFactoryVk.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <iterator>
#include <vector>
#include <map>
#include <limits>

namespace GEE::Rendering
{
	using namespace Diligent;
	namespace
	{
		constexpr RESOURCE_STATE_TRANSITION_MODE Transition = RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
		constexpr TEXTURE_FORMAT LinearFormat = TEX_FORMAT_RGBA16_FLOAT;
		static_assert(sizeof(FPreviewVertex) == 20);
		static_assert(sizeof(FPreviewInstance) == 144);

		RefCntAutoPtr<IShader> Compile(IRenderDevice* Device, const char* Source, const char* Entry, SHADER_TYPE Stage)
		{
			ShaderCreateInfo Info;
			Info.Desc.Name = Entry;
			Info.Desc.ShaderType = Stage;
			Info.EntryPoint = Entry;
			Info.Source = Source;
			Info.SourceLanguage = SHADER_SOURCE_LANGUAGE_HLSL;
			RefCntAutoPtr<IShader> Shader;
			Device->CreateShader(Info, &Shader);
			return Shader;
		}

		struct FImagePass
		{
			RefCntAutoPtr<IPipelineState> Pipeline;
			RefCntAutoPtr<IShaderResourceBinding> Binding;
			RefCntAutoPtr<ITexture> Texture;

			bool Resize(IRenderDevice* Device, const TextureDesc& Desc)
			{
				Binding.Release();
				Texture.Release();
				Device->CreateTexture(Desc, nullptr, &Texture);
				Pipeline->CreateShaderResourceBinding(&Binding, true);
				if (!Texture || !Binding)
				{
					return false;
				}
				IShaderResourceVariable* Image = Binding->GetVariableByName(SHADER_TYPE_PIXEL, "Image");
				if (!Image)
				{
					return false;
				}
				Image->Set(Texture->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE));
				return true;
			}

			void Draw(IDeviceContext* Context, ITextureView* Target)
			{
				Context->SetRenderTargets(1, &Target, nullptr, Transition);
				Context->SetPipelineState(Pipeline);
				Context->CommitShaderResources(Binding, Transition);
				Context->Draw(DrawAttribs{4, DRAW_FLAG_NONE});
			}
		};
	}

	struct FPreviewRenderer::FResources
	{
		RefCntAutoPtr<IRenderDevice> Device;
		RefCntAutoPtr<IDeviceContext> Context;
		RefCntAutoPtr<ISwapChain> Chain;
		RefCntAutoPtr<IPipelineState> Normal;
		RefCntAutoPtr<IPipelineState> Additive;
		RefCntAutoPtr<IBuffer> Buffer;
		FImagePass Background;
		FImagePass Display;
		RefCntAutoPtr<IPipelineState> MeshNormal;
		RefCntAutoPtr<IPipelineState> MeshAdditive;
		std::vector<RefCntAutoPtr<IBuffer>> Meshes;
		std::vector<RefCntAutoPtr<ITexture>> Images;
		std::map<std::array<std::size_t, 3>, RefCntAutoPtr<IShaderResourceBinding>> Materials;

		// 平面と立体のピクセルシェーダーは同じ画像の組を共有する。
		IShaderResourceBinding* Material(const FPreviewBatch& Batch)
		{
			const std::array<std::size_t, 3> Key{Batch.ImageIndex, Batch.MaskIndex, Batch.NoiseIndex};
			const auto Found = Materials.find(Key);
			if (Found != Materials.end())
			{
				return Found->second;
			}
			RefCntAutoPtr<IShaderResourceBinding> Binding;
			Normal->CreateShaderResourceBinding(&Binding, true);
			constexpr const char* Names[] = {"Image", "Mask", "Noise"};
			for (std::size_t I = 0; I < Key.size(); ++I)
			{
				IShaderResourceVariable* Slot = Binding ? Binding->GetVariableByName(SHADER_TYPE_PIXEL, Names[I]) : nullptr;
				if (!Slot || Key[I] >= Images.size())
				{
					return nullptr;
				}
				Slot->Set(Images[Key[I]]->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE));
			}
			return Materials.emplace(Key, std::move(Binding)).first->second;
		}

		void Drain()
		{
			if (Context)
			{
				Context->SetRenderTargets(0, nullptr, nullptr, Transition);
				Context->WaitForIdle();
			}
		}

		bool Resize(Uint32 Width, Uint32 Height)
		{
			if (Chain->GetDesc().Width != Width || Chain->GetDesc().Height != Height)
			{
				Drain();
				Chain->Resize(Width, Height);
				if (Chain->GetDesc().Width != Width || Chain->GetDesc().Height != Height)
				{
					return false;
				}
			}
			TextureDesc Desc;
			Desc.Type = RESOURCE_DIM_TEX_2D;
			Desc.Width = Width;
			Desc.Height = Height;
			Desc.Name = "Guides";
			Desc.Format = TEX_FORMAT_RGBA8_UNORM_SRGB;
			Desc.BindFlags = BIND_SHADER_RESOURCE;
			if (!Background.Resize(Device, Desc))
			{
				return false;
			}
			Desc.Name = "Linear preview";
			Desc.Format = LinearFormat;
			Desc.BindFlags = BIND_RENDER_TARGET | BIND_SHADER_RESOURCE;
			return Display.Resize(Device, Desc);
		}
	};

	FPreviewRenderer::FPreviewRenderer() : Resources(std::make_unique<FResources>())
	{
	}

	FPreviewRenderer::~FPreviewRenderer()
	{
		Resources->Drain();
	}

	EPreviewResult FPreviewRenderer::Open(void* Window, std::string_view Api, const char* ShaderSource,
	                                      Uint32 Width, Uint32 Height)
	{
		FResources& R = *Resources;
		SwapChainDesc Desc;
		Desc.Width = Width;
		Desc.Height = Height;
		Desc.DepthBufferFormat = TEX_FORMAT_UNKNOWN;
		Desc.ColorBufferFormat = TEX_FORMAT_BGRA8_UNORM_SRGB;
		const NativeWindow Target{static_cast<HWND>(Window)};
		if (Api == "D3D11")
		{
			IEngineFactoryD3D11* Factory = LoadAndGetEngineFactoryD3D11();
			if (Factory)
			{
				Factory->CreateDeviceAndContextsD3D11(EngineD3D11CreateInfo{}, &R.Device, &R.Context);
				if (R.Device && R.Context)
				{
					Factory->CreateSwapChainD3D11(R.Device, R.Context, Desc, {}, Target, &R.Chain);
				}
			}
		}
		else if (Api == "D3D12")
		{
			IEngineFactoryD3D12* Factory = LoadAndGetEngineFactoryD3D12();
			if (Factory && Factory->LoadD3D12())
			{
				Factory->CreateDeviceAndContextsD3D12(EngineD3D12CreateInfo{}, &R.Device, &R.Context);
				if (R.Device && R.Context)
				{
					Factory->CreateSwapChainD3D12(R.Device, R.Context, Desc, {}, Target, &R.Chain);
				}
			}
		}
		else if (Api == "Vulkan")
		{
			IEngineFactoryVk* Factory = LoadAndGetEngineFactoryVk();
			if (Factory)
			{
				Factory->CreateDeviceAndContextsVk(EngineVkCreateInfo{}, &R.Device, &R.Context);
				if (R.Device && R.Context)
				{
					Factory->CreateSwapChainVk(R.Device, R.Context, Desc, Target, &R.Chain);
				}
			}
		}
		if (!R.Device || !R.Context)
		{
			return EPreviewResult::Device;
		}
		if (!R.Chain || (R.Chain->GetDesc().ColorBufferFormat != TEX_FORMAT_BGRA8_UNORM_SRGB &&
		                 R.Chain->GetDesc().ColorBufferFormat != TEX_FORMAT_RGBA8_UNORM_SRGB))
		{
			return EPreviewResult::Surface;
		}
		const RefCntAutoPtr<IShader> Screen = Compile(R.Device, ShaderSource, "ScreenVS", SHADER_TYPE_VERTEX);
		const RefCntAutoPtr<IShader> Image = Compile(R.Device, ShaderSource, "ScreenPS", SHADER_TYPE_PIXEL);
		const RefCntAutoPtr<IShader> Plane = Compile(R.Device, ShaderSource, "PlaneVS", SHADER_TYPE_VERTEX);
		const RefCntAutoPtr<IShader> Color = Compile(R.Device, ShaderSource, "PlanePS", SHADER_TYPE_PIXEL);
		const RefCntAutoPtr<IShader> Mesh = Compile(R.Device, ShaderSource, "MeshVS", SHADER_TYPE_VERTEX);
		if (!Screen || !Image || !Plane || !Color || !Mesh)
		{
			return EPreviewResult::Shader;
		}
		GraphicsPipelineStateCreateInfo Info;
		Info.PSODesc.PipelineType = PIPELINE_TYPE_GRAPHICS;
		Info.PSODesc.ResourceLayout.DefaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
		Info.pVS = Screen;
		Info.pPS = Image;
		GraphicsPipelineDesc& Pipeline = Info.GraphicsPipeline;
		Pipeline.NumRenderTargets = 1;
		Pipeline.PrimitiveTopology = PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
		Pipeline.RasterizerDesc.CullMode = CULL_MODE_NONE;
		Pipeline.DepthStencilDesc.DepthEnable = false;
		Pipeline.DepthStencilDesc.DepthWriteEnable = false;
		Pipeline.RTVFormats[0] = LinearFormat;
		Info.PSODesc.Name = "Guides";
		R.Device->CreateGraphicsPipelineState(Info, &R.Background.Pipeline);
		Pipeline.RTVFormats[0] = R.Chain->GetDesc().ColorBufferFormat;
		Info.PSODesc.Name = "Display";
		R.Device->CreateGraphicsPipelineState(Info, &R.Display.Pipeline);
		Info.pVS = Plane;
		Info.pPS = Color;
		Pipeline.RTVFormats[0] = LinearFormat;
		Pipeline.RasterizerDesc.ScissorEnable = true;
		const LayoutElement Layout[] = {
			{0, 0, 4, VT_FLOAT32, false, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
			{1, 0, 4, VT_FLOAT32, false, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
			{2, 0, 4, VT_FLOAT32, false, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
			{3, 0, 4, VT_FLOAT32, false, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
			{4, 0, 4, VT_FLOAT32, false, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
			{5, 0, 4, VT_FLOAT32, false, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
			{6, 0, 4, VT_FLOAT32, false, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
			{7, 0, 4, VT_FLOAT32, false, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
			{8, 0, 4, VT_FLOAT32, false, INPUT_ELEMENT_FREQUENCY_PER_INSTANCE},
			{9, 1, 3, VT_FLOAT32, false},
			{10, 1, 2, VT_FLOAT32, false}};
		Pipeline.InputLayout.LayoutElements = Layout;
		Pipeline.InputLayout.NumElements = Uint32(std::size(Layout) - 2);
		RenderTargetBlendDesc& Blend = Pipeline.BlendDesc.RenderTargets[0];
		Blend.BlendEnable = true;
		Blend.SrcBlend = BLEND_FACTOR_SRC_ALPHA;
		Blend.DestBlend = BLEND_FACTOR_INV_SRC_ALPHA;
		Blend.RenderTargetWriteMask = COLOR_MASK_RGB;
		Info.PSODesc.Name = "Normal";
		R.Device->CreateGraphicsPipelineState(Info, &R.Normal);
		Blend.DestBlend = BLEND_FACTOR_ONE;
		Info.PSODesc.Name = "Additive";
		R.Device->CreateGraphicsPipelineState(Info, &R.Additive);
		Info.pVS = Mesh;
		Pipeline.InputLayout.NumElements = Uint32(std::size(Layout));
		Pipeline.PrimitiveTopology = PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		Pipeline.RasterizerDesc.CullMode = CULL_MODE_BACK;
		Pipeline.RasterizerDesc.FrontCounterClockwise = true;
		Info.PSODesc.Name = "Mesh additive";
		R.Device->CreateGraphicsPipelineState(Info, &R.MeshAdditive);
		Blend.DestBlend = BLEND_FACTOR_INV_SRC_ALPHA;
		Info.PSODesc.Name = "Mesh normal";
		R.Device->CreateGraphicsPipelineState(Info, &R.MeshNormal);
		if (!R.Background.Pipeline || !R.Display.Pipeline || !R.Normal || !R.Additive || !R.MeshNormal || !R.MeshAdditive)
		{
			return EPreviewResult::Shader;
		}
		constexpr Uint32 White = 0xffffffffu;
		return AddImage(&White, 1, 1, sizeof(White)) && R.Resize(Width, Height) ? EPreviewResult::Ready : EPreviewResult::Resource;
	}

	void FPreviewRenderer::ClearAssets()
	{
		Resources->Materials.clear();
		Resources->Images.resize(1);
		Resources->Meshes.clear();
	}

	bool FPreviewRenderer::AddMesh(std::span<const FPreviewVertex> Vertices)
	{
		if (Vertices.empty() || Vertices.size() % 3 || Vertices.size_bytes() > std::numeric_limits<Uint32>::max())
		{
			return false;
		}
		BufferDesc Desc;
		Desc.Name = "Mesh triangles";
		Desc.BindFlags = BIND_VERTEX_BUFFER;
		Desc.Usage = USAGE_IMMUTABLE;
		Desc.Size = Vertices.size_bytes();
		BufferData Data;
		Data.pData = Vertices.data();
		Data.DataSize = Desc.Size;
		RefCntAutoPtr<IBuffer> Buffer;
		Resources->Device->CreateBuffer(Desc, &Data, &Buffer);
		if (!Buffer)
		{
			return false;
		}
		Resources->Meshes.push_back(std::move(Buffer));
		return true;
	}

	bool FPreviewRenderer::AddImage(const void* Pixels, Uint32 Width, Uint32 Height, Uint32 RowBytes)
	{
		FResources& R = *Resources;
		TextureDesc Desc;
		Desc.Type = RESOURCE_DIM_TEX_2D;
		Desc.Width = Width;
		Desc.Height = Height;
		Desc.Name = "Effect image";
		Desc.Format = TEX_FORMAT_RGBA8_UNORM;
		Desc.BindFlags = BIND_SHADER_RESOURCE;
		RefCntAutoPtr<ITexture> Image;
		R.Device->CreateTexture(Desc, nullptr, &Image);
		if (!Image)
		{
			return false;
		}
		R.Context->UpdateTexture(Image, 0, 0, Box{0, Width, 0, Height},
		    TextureSubResData{Pixels, RowBytes}, Transition, Transition);
		R.Images.push_back(std::move(Image));
		return true;
	}

	std::string_view FPreviewRenderer::AdapterName() const
	{
		return Resources->Device->GetAdapterInfo().Description;
	}

	EPreviewResult FPreviewRenderer::Present(Uint32 Width, Uint32 Height, const void* Background,
	                                         Uint32 RowBytes, const std::array<int, 4>& Clip,
	                                         std::span<const FPreviewInstance> Instances,
	                                         std::span<const FPreviewBatch> Batches)
	{
		FResources& R = *Resources;
		if (R.Chain->GetDesc().Width != Width || R.Chain->GetDesc().Height != Height)
		{
			if (!Background || !R.Resize(Width, Height))
			{
				return EPreviewResult::Surface;
			}
		}
		if (Background)
		{
			R.Context->UpdateTexture(R.Background.Texture, 0, 0, Box{0, Width, 0, Height},
			    TextureSubResData{Background, RowBytes}, Transition, Transition);
		}
		if (!Instances.empty())
		{
			if (!R.Buffer || R.Buffer->GetDesc().Size < Instances.size_bytes())
			{
				BufferDesc Desc;
				Desc.Name = "Preview instances";
				Desc.BindFlags = BIND_VERTEX_BUFFER;
				Desc.Size = std::bit_ceil(Instances.size_bytes());
				R.Buffer.Release();
				R.Device->CreateBuffer(Desc, nullptr, &R.Buffer);
				if (!R.Buffer)
				{
					return EPreviewResult::Resource;
				}
			}
			R.Context->UpdateBuffer(R.Buffer, 0, Instances.size_bytes(), Instances.data(), Transition);
		}
		R.Background.Draw(R.Context, R.Display.Texture->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET));
		const Rect Bounds{Clip[0], Clip[1], Clip[2], Clip[3]};
		for (const FPreviewBatch& Batch : Batches)
		{
			IShaderResourceBinding* Binding = R.Material(Batch);
			if (!Binding || Batch.MeshIndex > R.Meshes.size())
			{
				return EPreviewResult::Resource;
			}
			const Uint64 Offsets[] = {Uint64(Batch.Begin) * sizeof(FPreviewInstance), 0};
			IBuffer* Buffers[] = {R.Buffer, nullptr};
			Uint32 VertexCount = 4;
			if (Batch.MeshIndex)
			{
				Buffers[1] = R.Meshes[Batch.MeshIndex - 1];
				VertexCount = Uint32(Buffers[1]->GetDesc().Size / sizeof(FPreviewVertex));
				R.Context->SetPipelineState(Batch.bAdditive ? R.MeshAdditive : R.MeshNormal);
			}
			else
			{
				R.Context->SetPipelineState(Batch.bAdditive ? R.Additive : R.Normal);
			}
			R.Context->SetVertexBuffers(0, Batch.MeshIndex ? 2 : 1, Buffers, Offsets, Transition, SET_VERTEX_BUFFERS_FLAG_RESET);
			R.Context->CommitShaderResources(Binding, Transition);
			R.Context->SetScissorRects(1, &Bounds, Width, Height);
			R.Context->Draw(DrawAttribs{VertexCount, DRAW_FLAG_NONE, Batch.Count});
		}
		ITextureView* Back = R.Chain->GetCurrentBackBufferRTV();
		if (!Back)
		{
			return EPreviewResult::Surface;
		}
		R.Display.Draw(R.Context, Back);
		R.Chain->Present(0);
		return EPreviewResult::Ready;
	}

#ifdef GEE_SMOKE
	bool FPreviewRenderer::ReadFrame(void* OutData, std::size_t RowBytes)
	{
		FResources& R = *Resources;
		TextureDesc Desc = R.Display.Texture->GetDesc();
		Desc.BindFlags = BIND_NONE;
		Desc.Usage = USAGE_STAGING;
		Desc.CPUAccessFlags = CPU_ACCESS_READ;
		RefCntAutoPtr<ITexture> Copy;
		R.Device->CreateTexture(Desc, nullptr, &Copy);
		if (!Copy || RowBytes < Desc.Width * 8)
		{
			return false;
		}
		R.Context->CopyTexture(CopyTextureAttribs{R.Display.Texture, Transition, Copy, Transition});
		R.Context->Flush();
		R.Context->WaitForIdle();
		MappedTextureSubresource Mapped{};
		R.Context->MapTextureSubresource(Copy, 0, 0, MAP_READ, MAP_FLAG_DO_NOT_WAIT, nullptr, Mapped);
		if (!Mapped.pData)
		{
			return false;
		}
		for (Uint32 Row = 0; Row < Desc.Height; ++Row)
		{
			std::memcpy(static_cast<char*>(OutData) + RowBytes * Row,
			    static_cast<const char*>(Mapped.pData) + Row * Mapped.Stride, Desc.Width * 8);
		}
		R.Context->UnmapTextureSubresource(Copy, 0, 0);
		return true;
	}
#endif
}
