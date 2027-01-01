#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
#include <memory>
#include <span>
#include <string_view>

namespace GEE::Rendering
{
	/** 三角形リストの位置（m）と左上原点のテクスチャ座標。 */
	struct FPreviewVertex
	{
		std::array<float, 3> Position;
		std::array<float, 2> UV;
	};

	/** 透視除算前の中心・半軸、局所座標の分母、反復数・内径比・開始角・角度幅、線形色。 */
	struct FPreviewInstance
	{
		std::array<float, 4> CenterAndX;
		std::array<float, 4> YAndDepth;
		std::array<float, 4> Shape;
		std::array<float, 4> Color;
		/** 帯は先頭2行を両端の中心・半幅として使う。ここには両端のUと減衰前の残存比を渡す。 */
		std::array<float, 4> Ribbon{};
		/** 立体では先頭3行がクリップ座標の X、Y、W。以下は全形状共通。 */
		std::array<float, 4> UV{0, 0, 1, 0};
		std::array<float, 4> Cell{0, 0, 1, 1};
		std::array<float, 4> Edge{};
		std::array<float, 4> Dissolve{-1, 0, 0, 0};
	};

	/** 表示順を維持した隣接インスタンスの範囲。 */
	struct FPreviewBatch
	{
		std::uint32_t Begin;
		std::uint32_t Count;
		bool bAdditive;
		std::size_t ImageIndex;
		std::size_t MaskIndex{};
		std::size_t NoiseIndex{};
		std::size_t MeshIndex{};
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
		/** 画像と立体を解除する。添字 0 は白画像と平面を表す。 */
		void ClearAssets();
		/** 三角形リストを GPU に複製する。登録番号は 1 から順に割り当てる。 */
		bool AddMesh(std::span<const FPreviewVertex> Vertices);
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
