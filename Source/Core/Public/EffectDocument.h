#pragma once
#include "EffectIds.h"
#include "EffectLayer.h"
#include "EffectAsset.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace GEE::Core
{
	/** 作品の保存対象。層配列の先頭が最前面。 */
	struct FEffectDocument
	{
		std::uint32_t FormatVersion = 1;
		FDocumentId DocumentId{};
		std::string Name{};
		double DurationSeconds{};
		std::uint32_t FramesPerSecond{};
		std::array<std::uint32_t, 2> Resolution{};
		std::uint32_t Seed{};
		std::vector<FEffectAsset> Assets{};
		std::vector<FEffectLayer> Layers{};
		bool operator==(const FEffectDocument&) const = default;
	};
}
