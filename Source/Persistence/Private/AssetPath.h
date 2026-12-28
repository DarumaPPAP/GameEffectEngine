#pragma once
#include "DocumentIO.h"
#include <expected>
#include <filesystem>
#include <vector>

namespace GEE::Persistence::Private
{
	std::expected<std::vector<FMissingAsset>, FDocumentError> CheckAssets(const Core::FEffectDocument& Document,
	                                                                      const std::filesystem::path& Directory);
}
