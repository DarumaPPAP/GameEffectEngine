#pragma once
#include "EffectIds.h"
#include <cstdint>
#include <cmath>
#include <expected>
#include <optional>
#include <string>

namespace GEE::Core
{
	struct FEffectDocument;

	/** 作品内の問題の位置と理由。 */
	struct FValidationError
	{
		std::string Location;
		std::string Reason;
		/** 親・帯の参照先がない場合、操作の取り消し後も特定できる参照元のID。 */
		std::optional<FLayerId> ReferencingLayer{};
	};

	/** 形式版1の読込精度と、編集確定・評価に必要な時間分解能を区別する。 */
	enum class ETimePrecision
	{
		Stored,
		Evaluation
	};

	/** 評価の秒あたりの整数刻み数。寿命比の重複判定にも同じ桁数を使う。 */
	inline constexpr double TicksPerSecond = 1e9;

	/** 最も近い整数刻みに丸める。負値・非有限値・表現範囲外は -1。 */
	[[nodiscard]] inline std::int64_t Ticks(double Seconds)
	{
		const double Rounded = std::round(Seconds * TicksPerSecond);
		if (!(Seconds >= 0 && Rounded < 0x1p63))
		{
			return -1;
		}
		return static_cast<std::int64_t>(Rounded);
	}

	/** 保存対象の値と参照を検査する。元の配列順は変更しない。 */
	[[nodiscard]] std::expected<void, FValidationError> ValidateDocument(
	    const FEffectDocument& Document, ETimePrecision Precision = ETimePrecision::Stored);
}
