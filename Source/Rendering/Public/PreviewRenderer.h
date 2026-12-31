#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
#include <memory>
#include <span>
#include <string_view>

namespace GEE::Rendering
{
	/** 透視除算前の中心・半軸、局所座標の分母、反復数・内径比・開始角・角度幅、線形色。 */
	struct FPreviewInstance
	{
		std::array<float, 4> CenterAndX;
		std::array<float, 4> YAndDepth;
		std::array<float, 4> Shape;
		std::array<float, 4> Color;
		/** 帯は先頭2行を両端の中心・半幅として使う。ここには両端のUと減衰前の残存比を渡す。 */
		std::array<float, 4> Ribbon{};
	};

	/** 表示順を維持した隣接インスタンスの範囲。 */
	struct FPreviewBatch
	{
		std::uint32_t Begin;
		std::uint32_t Count;
		bool bAdditive;
		std::size_t ImageIndex;
	};

	/** 表示先の初期化・更新で失敗した段階。 */
	enum class EPreviewResult
	{
		Ready,
		Device,
		Surface,
		Shader,
		Resource
	};

	/** Windows の単一の表示先を借り、描画資源だけを所有する。 */
	class FPreviewRenderer
	{
	public:
		FPreviewRenderer();
		~FPreviewRenderer();
		/** デバイスと表示先を選択し、共通シェーダーをコンパイルする。 */
		EPreviewResult Open(void* Window, std::string_view Api, const char* ShaderSource,
		                    std::uint32_t Width, std::uint32_t Height);
		/** 初期化後に選択されたアダプター名。参照は描画資源と同じ寿命。 */
		std::string_view AdapterName() const;
		/** 作品の切替時に画像の登録を解除する。添字 0 は常に白。 */
		void ClearImages();
		/** sRGB の RGBA8 画像を登録順に保持する。行間の単位はバイト。 */
		bool AddImage(const void* Pixels, std::uint32_t Width, std::uint32_t Height, std::uint32_t RowBytes);
		/** 背景は変更時のみ渡す。寸法は物理ピクセル、表示範囲は左上と右下。 */
		EPreviewResult Present(std::uint32_t Width, std::uint32_t Height, const void* Background,
		                       std::uint32_t RowBytes, const std::array<int, 4>& Clip,
		                       std::span<const FPreviewInstance> Instances, std::span<const FPreviewBatch> Batches);

#ifdef GEE_SMOKE
		/** 試験時だけ直前の線形画像を読み出す。 */
		bool ReadFrame(void* OutData, std::size_t RowBytes);
#endif

	private:
		struct FResources;
		std::unique_ptr<FResources> Resources;
	};
}
