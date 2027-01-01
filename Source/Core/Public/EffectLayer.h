#pragma once
#include "EffectIds.h"
#include "EffectTrack.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace GEE::Core
{
	/** 層の位置、回転、拡縮。 */
	struct FEffectTransform
	{
		std::array<double, 3> PositionMeters{};
		std::array<double, 3> RotationDegrees{};
		std::array<double, 3> Scale{};
		bool operator==(const FEffectTransform&) const = default;
	};

	/** 点からの発生。 */
	struct FPointRegion
	{

		bool operator==(const FPointRegion&) const = default;
	};

	/** 円周からの発生。 */
	struct FCircleRegion
	{
		double RadiusMeters{};
		bool operator==(const FCircleRegion&) const = default;
	};

	/** 球内からの発生。 */
	struct FSphereRegion
	{
		double RadiusMeters{};
		bool operator==(const FSphereRegion&) const = default;
	};

	/** 平面の全幅と全高。 */
	struct FPlaneRegion
	{
		std::array<double, 2> ExtentMeters{};
		bool operator==(const FPlaneRegion&) const = default;
	};

	/** 円錐の寸法。 */
	struct FConeRegion
	{
		double RadiusMeters{};
		double HeightMeters{};
		bool operator==(const FConeRegion&) const = default;
	};

	/** 発生領域。 */
	using FEmissionRegion = std::variant<FPointRegion, FCircleRegion, FSphereRegion, FPlaneRegion, FConeRegion>;

	/** 放出方向。 */
	enum class EDirection
	{
		Radial,
		Up
	};

	/** 放出後の座標系。 */
	enum class EEmissionSpace
	{
		Follow,
		World
	};

	/** 区間内の単体表示。 */
	struct FSingleEmission
	{

		bool operator==(const FSingleEmission&) const = default;
	};

	/** 一括発生の個数と初期条件。 */
	struct FBurstEmission
	{
		std::uint32_t BurstCount{};
		FEmissionRegion Region{};
		std::array<double, 2> LifeSeconds{};
		std::array<double, 2> SpeedMetersPerSecond{};
		EDirection Direction{};
		EEmissionSpace Space{};
		bool operator==(const FBurstEmission&) const = default;
	};

	/** 連続発生の毎秒個数と初期条件。 */
	struct FRateEmission
	{
		double ParticlesPerSecond{};
		FEmissionRegion Region{};
		std::array<double, 2> LifeSeconds{};
		std::array<double, 2> SpeedMetersPerSecond{};
		EDirection Direction{};
		EEmissionSpace Space{};
		bool operator==(const FRateEmission&) const = default;
	};

	/** 発生方式別の入力値。 */
	using FEmission = std::variant<FSingleEmission, FBurstEmission, FRateEmission>;

	/** 加速度、抵抗、回転、揺らぎと任意の経路。 */
	struct FEffectMotion
	{
		std::array<double, 3> Acceleration{};
		double Drag{};
		std::array<double, 3> SpinDegreesPerSecond{};
		double AmplitudeMeters{};
		double FrequencyHz{};
		std::optional<std::array<double, 3>> OffsetMeters{};
		std::optional<std::array<double, 3>> RotationDegrees{};
		std::optional<std::array<double, 3>> Scale{};
		std::optional<std::vector<std::array<double, 3>>> Path{};
		std::optional<double> Progress{};
		bool operator==(const FEffectMotion&) const = default;
	};

	/** 円形図形の種類。 */
	enum class EArcKind
	{
		Circle,
		Ring,
		Sector
	};

	/** 円形図形の寸法と表示区間。 */
	struct FArcShape
	{
		EArcKind Kind{};
		double RadiusMeters{};
		double WidthMeters{};
		double AngleDegrees{};
		std::array<double, 2> Trim{};
		std::uint32_t Copies{};
		bool operator==(const FArcShape&) const = default;
	};

	/** 線の種類。 */
	enum class ELineKind
	{
		Line,
		Polyline
	};

	/** 線の点列、幅と表示区間。 */
	struct FLineShape
	{
		ELineKind Kind{};
		std::vector<std::array<double, 3>> Points{};
		double WidthMeters{};
		std::array<double, 2> Trim{};
		std::uint32_t Copies{};
		bool operator==(const FLineShape&) const = default;
	};

	/** 平面の向き。 */
	enum class EFacing
	{
		Camera,
		Fixed,
		Velocity
	};

	/** 平面の向きと伸長倍率。 */
	struct FPlaneShape
	{
		EFacing Facing{};
		double Stretch{};
		bool operator==(const FPlaneShape&) const = default;
	};

	/** 基本立体の種類。 */
	enum class ESolidKind
	{
		Sphere,
		Cylinder,
		Cone
	};

	/** 基本立体の種類。 */
	struct FSolidShape
	{
		ESolidKind Kind{};
		bool operator==(const FSolidShape&) const = default;
	};

	/** 外部メッシュ参照。 */
	struct FMeshShape
	{
		FAssetId AssetId{};
		bool operator==(const FMeshShape&) const = default;
	};

	/** 帯のローカル経路。 */
	struct FRibbonPath
	{
		std::vector<std::array<double, 3>> Points{};
		std::array<double, 2> Trim{};
		bool operator==(const FRibbonPath&) const = default;
	};

	/** 帯の両端の参照。 */
	struct FRibbonEnds
	{
		FLayerId StartLayerId{};
		FLayerId EndLayerId{};
		double JitterMeters{};
		bool operator==(const FRibbonEnds&) const = default;
	};

	/** 帯の残存量の単位。 */
	enum class EHistoryLimit
	{
		Seconds,
		Meters
	};

	/** 残す軌跡の対象と上限。 */
	struct FRibbonHistory
	{
		FLayerId TargetLayerId{};
		EHistoryLimit Limit{};
		double Amount{};
		bool operator==(const FRibbonHistory&) const = default;
	};

	/** 帯の生成元。 */
	using FRibbonSource = std::variant<FRibbonPath, FRibbonEnds, FRibbonHistory>;

	/** 帯のテクスチャ座標の扱い。 */
	enum class ERibbonUV
	{
		Stretch,
		Repeat
	};

	/** 帯の寸法と生成元。 */
	struct FRibbonShape
	{
		double WidthMeters{};
		ERibbonUV UV{};
		double Fade{};
		FRibbonSource Source{};
		bool operator==(const FRibbonShape&) const = default;
	};

	/** 描画する形状。 */
	using FEffectShape = std::variant<FArcShape, FLineShape, FPlaneShape, FSolidShape, FMeshShape, FRibbonShape>;

	/** 溶解ノイズと縁の設定。 */
	struct FDissolveSettings
	{
		FAssetId NoiseId{};
		double Threshold{};
		double Edge{};
		std::array<double, 3> EdgeColor{};
		bool operator==(const FDissolveSettings&) const = default;
	};

	/** 画像シートの分割と再生条件。 */
	struct FSpriteSheet
	{
		std::uint32_t Columns{};
		std::uint32_t Rows{};
		std::uint32_t StartFrameIndex{};
		std::uint32_t FrameCount{};
		double FramesPerSecond{};
		bool bLoop{};
		/** 元画像を空のセルを作らずに等分できるかをピクセル単位で確認する。 */
		bool CanDivide(std::uint32_t Width, std::uint32_t Height) const
		{
			return Width && Height && Columns && Rows && Width % Columns == 0 && Height % Rows == 0;
		}
		bool operator==(const FSpriteSheet&) const = default;
	};

	/** 合成方法。 */
	enum class EBlendMode
	{
		Alpha,
		Additive
	};

	/** 線形色と表面の設定。 */
	struct FEffectSurface
	{
		std::array<double, 3> Color{};
		double Opacity{};
		double Emission{};
		EBlendMode Blend{};
		std::array<double, 2> UVSpeed{};
		double UVSpin{};
		std::optional<FAssetId> ImageId{};
		std::optional<FAssetId> MaskId{};
		std::optional<FDissolveSettings> Dissolve{};
		std::optional<FSpriteSheet> Sheet{};
		bool operator==(const FEffectSurface&) const = default;
	};

	/** 表示順を持つ作品内の一層。 */
	struct FEffectLayer
	{
		FLayerId LayerId{};
		std::string Name{};
		bool bIsVisible{};
		std::optional<FLayerId> ParentLayerId{};
		double StartTimeSeconds{};
		double EndTimeSeconds{};
		std::optional<double> PeriodSeconds{};
		FEffectTransform Transform{};
		FEmission Emission{};
		FEffectMotion Motion{};
		FEffectShape Shape{};
		FEffectSurface Surface{};
		std::vector<FEffectTrack> Tracks{};
		bool operator==(const FEffectLayer&) const = default;
	};
}
