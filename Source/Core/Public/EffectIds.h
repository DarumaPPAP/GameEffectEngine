#pragma once

#include <string>

namespace GEE::Core
{
	/** 作品の識別子。 */
	struct FDocumentId
	{
		std::string Value{};
		bool operator==(const FDocumentId&) const = default;
	};

	/** 表示順から独立した層の識別子。 */
	struct FLayerId
	{
		std::string Value{};
		bool operator==(const FLayerId&) const = default;
	};

	/** 作品内の素材の識別子。 */
	struct FAssetId
	{
		std::string Value{};
		bool operator==(const FAssetId&) const = default;
	};

	/** 層と属性の組内のキー識別子。 */
	struct FKeyId
	{
		std::string Value{};
		bool operator==(const FKeyId&) const = default;
	};
}
