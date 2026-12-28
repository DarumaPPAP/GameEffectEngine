#pragma once
#include "EffectIds.h"
#include <string>

namespace GEE::Core
{
	/** 素材の用途。 */
	enum class EAssetKind
	{
		Image,
		Mesh
	};

	/** 作品ルートからの相対参照。 */
	struct FEffectAsset
	{
		FAssetId AssetId{};
		std::string Name{};
		EAssetKind Kind{};
		std::string RelativePath{};
		bool operator==(const FEffectAsset&) const = default;
	};
}
