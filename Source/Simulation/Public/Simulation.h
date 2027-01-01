#pragma once
#include "DocumentValidation.h"
#include "EffectDocument.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <vector>

namespace GEE::Simulation
{
	/** 時刻昇順の空でないキー列を評価する。Time はキーと同じ単位で渡す。 */
	double Interpolate(std::span<const Core::FEffectKey> Keys, double Time);

	/** XYZ または線形 RGB の3成分。 */
	using FVector = std::array<double, 3>;

	/** 合成順で保持する層の共有データ。粒は配列添字だけを持つ。 */
	struct FLayer
	{
		Core::FLayerId Id;
		Core::FEffectShape Shape;
		Core::FEffectSurface Surface;
	};

	/** 誕生時の識別情報とローカル初速。時刻・寿命の単位は ns。 */
	struct FBirth
	{
		std::size_t LayerIndex;
		std::int64_t Cycle;
		std::int64_t Ordinal;
		std::int64_t Time;
		std::int64_t Life;
		FVector Velocity;
		bool operator==(const FBirth&) const = default;
	};

	/** 生存要素。世界位置は m。発生元の親込み基底の列と、粒自身の追加回転・倍率を分ける。 */
	struct FElement
	{
		FBirth Birth;
		double AgeSeconds;
		double LifeRatio;
		FVector Position;
		/** 速度向き平面の世界空間の進行方向。長さは使用しない。 */
		FVector TravelDirection;
		std::array<FVector, 3> Basis;
		FVector RotationDegrees;
		FVector Scale;
		FVector Color;
		double Opacity;
		double Emission;
		double RadiusMeters;
		double WidthMeters;
		double AngleDegrees;
		std::array<double, 2> Trim;
		double DissolveThreshold;
		/** 帯だけが持つ世界座標の点列。履歴は過去から現在の順。 */
		std::vector<FVector> RibbonPoints;
		bool operator==(const FElement&) const = default;
	};

	/** 作品順、周期、発生順の連続配列。要素数が表示対象の生存数。 */
	using FFrame = std::vector<FElement>;

	/** 作品から独立して共有値、解決済みの親、曲線、発生条件を所有する。 */
	class FSimulation
	{
	  public:
		/** 値・参照・時間分解能を検査して変換する。帯の参照先は表示順と独立に解決する。 */
		[[nodiscard]] static std::expected<FSimulation, Core::FValidationError> Compile(
		    const Core::FEffectDocument& Document);
		/** この評価データが有効な間だけ参照できる。 */
		std::span<const FLayer> Layers() const;
		/** 0以上で作品終端未満の秒を直接評価。発生候補と帯の標本の合計が呼出側の予算を超える場合も部分結果を返さない。再利用可能な出力領域は移動で渡す。 */
		[[nodiscard]] std::expected<FFrame, Core::FValidationError> Evaluate(double TimeSeconds,
		                                                                     std::size_t MaxCandidates,
		                                                                     FFrame Storage = {}) const;

	  private:
		FSimulation() = default;
		enum class ETarget
		{
			Position,
			Rotation,
			Scale,
			Offset,
			ParticleRotation,
			ParticleScale,
			Color,
			Opacity,
			Emission,
			Radius,
			Width,
			Angle,
			TrimStart,
			TrimEnd,
			Threshold,
			Progress
		};
		struct FCurve
		{
			ETarget Target;
			std::size_t Component;
			Core::ETimeAxis Axis;
			std::vector<Core::FEffectKey> Keys;
		};
		struct FSource
		{
			std::optional<std::size_t> Parent;
			std::int64_t Start;
			std::int64_t End;
			std::int64_t Period;
			std::int64_t MaxLife;
			bool bVisible;
			std::uint32_t Hash;
			Core::FEmission Emission;
			Core::FEffectMotion Motion;
			std::vector<double> Distances;
			Core::FEffectTransform Transform;
			std::vector<FCurve> Curves;
			std::array<std::size_t, 2> Anchors{};
			std::vector<std::int64_t> HistoryKeys;
		};
		struct FPlacement
		{
			FVector Origin;
			std::array<FVector, 3> Basis;
		};
		FPlacement Placement(std::size_t Index, std::int64_t Time) const;
		bool BuildRibbon(const Core::FRibbonShape& Ribbon, std::int64_t Time, std::uint32_t Hash,
		                 FElement& OutElement, std::size_t& Remaining) const;
		bool Sample(const FSource& Source, const FPlacement& Frame, std::int64_t Time, std::uint32_t Hash,
		            FElement& OutElement) const;
		std::int64_t Duration;
		std::vector<FLayer> Shared;
		std::vector<FSource> Sources;
	};
}
