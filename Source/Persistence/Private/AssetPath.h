#pragma once
#include "DocumentIO.h"
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace GEE::Persistence::Private
{
	/** 保存時だけ比較元のパス一覧を渡し、新規素材の欠損を拒否する。 */
	std::expected<std::vector<FMissingAsset>, FDocumentError> CheckAssets(
	    const Core::FEffectDocument& Document, const std::filesystem::path& Directory,
	    std::optional<std::span<const std::string>> SavedPaths = std::nullopt);
}
