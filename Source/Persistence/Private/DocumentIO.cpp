#include "DocumentIO.h"
#include "AssetPath.h"
#include "DocumentJson.h"
#include "FileReplacement.h"
#include "DocumentValidation.h"
#include <algorithm>
#include <utility>

namespace GEE::Persistence
{
	namespace
	{
		std::expected<std::filesystem::path, FDocumentError> AbsolutePath(const std::filesystem::path& Path)
		{
			std::error_code Error;
			std::filesystem::path Result = std::filesystem::absolute(Path, Error);
			if (Error || Path.filename().empty())
			{
				return std::unexpected(FDocumentError{EDocumentError::FileAccess, "/", "保存先のパスが不正です"});
			}
			return Result;
		}
	}

	std::expected<FLoadedDocument, FDocumentError> LoadDocument(const std::filesystem::path& FilePath)
	{
		std::expected<std::filesystem::path, FDocumentError> Path = AbsolutePath(FilePath);
		if (!Path)
		{
			return std::unexpected(Path.error());
		}
		std::expected<std::string, FDocumentError> Bytes = Private::ReadFileBytes(*Path);
		if (!Bytes)
		{
			return std::unexpected(Bytes.error());
		}
		std::expected<Core::FEffectDocument, FDocumentError> Document = Private::ReadDocumentJson(*Bytes);
		if (!Document)
		{
			return std::unexpected(Document.error());
		}
		std::expected<void, Core::FValidationError> Check = Core::ValidateDocument(*Document);
		if (!Check)
		{
			return std::unexpected(
			    FDocumentError{EDocumentError::InvalidDocument, Check.error().Location, Check.error().Reason});
		}
		std::expected<std::vector<FMissingAsset>, FDocumentError> Missing =
		    Private::CheckAssets(*Document, Path->parent_path());
		if (!Missing)
		{
			return std::unexpected(Missing.error());
		}
		return FLoadedDocument{std::move(*Document), {{std::move(*Path), std::move(*Bytes)}, std::move(*Missing)}};
	}

	std::expected<FSaveResult, FDocumentError> SaveDocument(const Core::FEffectDocument& Document,
	                                                        const std::filesystem::path& FilePath,
	                                                        const FFileSnapshot* Expected)
	{
		std::expected<std::filesystem::path, FDocumentError> Path = AbsolutePath(FilePath);
		if (!Path)
		{
			return std::unexpected(Path.error());
		}
		if (Expected && Expected->Path != *Path)
		{
			return std::unexpected(FDocumentError{EDocumentError::Conflict, "/", "比較元と保存先が異なります"});
		}
		std::expected<void, Core::FValidationError> Check = Core::ValidateDocument(Document);
		if (!Check)
		{
			return std::unexpected(
			    FDocumentError{EDocumentError::InvalidDocument, Check.error().Location, Check.error().Reason});
		}
		std::expected<std::vector<FMissingAsset>, FDocumentError> Missing =
		    Private::CheckAssets(Document, Path->parent_path());
		if (!Missing)
		{
			return std::unexpected(Missing.error());
		}
		if (!Expected && !Missing->empty())
		{
			return std::unexpected(
			    FDocumentError{EDocumentError::FileAccess, "/assets", "新規保存先に素材が不足しています"});
		}
		// 呼出元の配列順と表示順を保ち、保存対象のコピーだけを整列する。
		Core::FEffectDocument Ordered = Document;
		std::ranges::sort(Ordered.Assets, {},
		                  [](const Core::FEffectAsset& Asset) -> const std::string&
		                  {
			                  return Asset.AssetId.Value;
		                  });
		for (Core::FEffectLayer& Layer : Ordered.Layers)
		{
			std::ranges::sort(Layer.Tracks, {}, &Core::FEffectTrack::PropertyId);
			for (Core::FEffectTrack& Track : Layer.Tracks)
			{
				std::ranges::sort(Track.Keys, {}, &Core::FEffectKey::Time);
			}
		}
		std::expected<std::string, FDocumentError> Bytes = Private::WriteDocumentJson(Ordered);
		if (!Bytes)
		{
			return std::unexpected(Bytes.error());
		}
		FFileSnapshot Output{std::move(*Path), std::move(*Bytes)};
		std::expected<void, FDocumentError> Saved = Private::WriteAndReplace(Output, Expected, Ordered);
		if (!Saved)
		{
			return std::unexpected(Saved.error());
		}
		return FSaveResult{std::move(Output), std::move(*Missing)};
	}
}
