#pragma once
#include "DocumentIO.h"
#include <filesystem>
#include <expected>
#include <string>

namespace GEE::Persistence::Private
{
	std::expected<std::string, FDocumentError> ReadFileBytes(const std::filesystem::path& Path);
	std::expected<void, FDocumentError> WriteAndReplace(const FFileSnapshot& Output, const FFileSnapshot* Expected,
	                                                    const Core::FEffectDocument& Ordered);
}
