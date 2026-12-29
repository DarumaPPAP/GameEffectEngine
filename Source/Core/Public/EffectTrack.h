#pragma once
#include "EffectIds.h"
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace GEE::Core
{
	/** キーの時間基準。 */
	enum class ETimeAxis
	{
		Seconds,
		LifeRatio
	};

	/** 左キーからの補間方式。 */
	enum class EInterpolationMode
	{
		Hold,
		Linear,
		Bezier
	};

	/** 所属トラックの時間軸で表した時刻と値。制御点は相対時間比と絶対値の組。 */
	struct FEffectKey
	{
		FKeyId KeyId{};
		double Time{};
		double Value{};
		EInterpolationMode Interpolation{};
		std::optional<std::array<std::array<double, 2>, 2>> Handles{};
		bool operator==(const FEffectKey&) const = default;
	};

	/** 一つの属性成分に対応するキー列。 */
	struct FEffectTrack
	{
		std::string PropertyId{};
		ETimeAxis TimeAxis{};
		std::vector<FEffectKey> Keys{};
		bool operator==(const FEffectTrack&) const = default;
	};
}
