#pragma once
#include <expected>
#include <string>

namespace GEE::Core
{
	struct FEffectDocument;

	/** 作品内の問題の位置と理由。 */
	struct FValidationError
	{
		std::string Location;
		std::string Reason;
	};

	/** 保存対象の値と参照を検査する。元の配列順は変更しない。 */
	[[nodiscard]] std::expected<void, FValidationError> ValidateDocument(const FEffectDocument& Document);
}
