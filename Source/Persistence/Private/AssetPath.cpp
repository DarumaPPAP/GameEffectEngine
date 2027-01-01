#include "AssetPath.h"
#include "EffectLayer.h"
#include <Windows.h>
#include <algorithm>
#include <array>
#include <fstream>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace GEE::Persistence::Private
{
	namespace
	{
		// Core が厳密に照合した assets/<ID>.<拡張子> の両階層を調べる。リンク切れも欠損扱いにはしない。
		std::expected<bool, FDocumentError> IsPresent(const std::filesystem::path& Path, bool bDirectory)
		{
			const DWORD Attributes = GetFileAttributesW(Path.c_str());
			if (Attributes == INVALID_FILE_ATTRIBUTES)
			{
				const DWORD Error = GetLastError();
				if (Error == ERROR_FILE_NOT_FOUND || Error == ERROR_PATH_NOT_FOUND)
				{
					return false;
				}
				return std::unexpected(FDocumentError{EDocumentError::FileAccess, "/assets",
				                                      "素材を確認できません: " + std::to_string(Error)});
			}
			if ((Attributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
			    ((Attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) != bDirectory)
			{
				return std::unexpected(FDocumentError{EDocumentError::UnsafeAsset, "/assets",
				                                      "外部リンクまたは種別の異なるパスです"});
			}
			if (!bDirectory)
			{
				// 別の作品からも書き換えられる実体を参照先にしない。
				std::error_code Error;
				const std::uintmax_t LinkCount = std::filesystem::hard_link_count(Path, Error);
				if (Error || LinkCount != 1)
				{
					return std::unexpected(FDocumentError{EDocumentError::UnsafeAsset, "/assets",
					                                      "素材が単独のファイルであることを確認できません"});
				}
			}
			return true;
		}
	}

	std::expected<std::vector<FMissingAsset>, FDocumentError> CheckAssets(
	    const Core::FEffectDocument& Document, const std::filesystem::path& Directory,
	    std::optional<std::span<const std::string>> SavedPaths)
	{
		std::vector<FMissingAsset> Missing;
		if (Document.Assets.empty())
		{
			return Missing;
		}
		std::expected<bool, FDocumentError> Folder = IsPresent(Directory / L"assets", true);
		if (!Folder)
		{
			return std::unexpected(Folder.error());
		}
		std::unordered_map<std::string, std::size_t> Indices;
		for (const Core::FEffectAsset& Asset : Document.Assets)
		{
			if (*Folder)
			{
				std::expected<bool, FDocumentError> File = IsPresent(Directory / Asset.RelativePath, false);
				if (!File)
				{
					return std::unexpected(File.error());
				}
				if (*File)
				{
					continue;
				}
			}
			if (SavedPaths && !std::ranges::binary_search(*SavedPaths, Asset.RelativePath))
			{
				return std::unexpected(FDocumentError{EDocumentError::FileAccess, "/assets",
				                                      "新規素材が見つかりません: " + Asset.RelativePath});
			}
			Indices.emplace(Asset.AssetId.Value, Missing.size());
			Missing.push_back({Asset.AssetId, {}});
		}
		if (Missing.empty())
		{
			return Missing;
		}
		for (const Core::FEffectLayer& Layer : Document.Layers)
		{
			const auto Record = [&](const Core::FAssetId& Id)
			{
				const auto Found = Indices.find(Id.Value);
				if (Found != Indices.end())
				{
					std::vector<Core::FLayerId>& Layers = Missing[Found->second].Layers;
					if (Layers.empty() || Layers.back() != Layer.LayerId)
					{
						Layers.push_back(Layer.LayerId);
					}
				}
			};
			if (Layer.Surface.ImageId)
			{
				Record(*Layer.Surface.ImageId);
			}
			if (Layer.Surface.MaskId)
			{
				Record(*Layer.Surface.MaskId);
			}
			if (Layer.Surface.Dissolve)
			{
				Record(Layer.Surface.Dissolve->NoiseId);
			}
			if (const Core::FMeshShape* Mesh = std::get_if<Core::FMeshShape>(&Layer.Shape))
			{
				Record(Mesh->AssetId);
			}
		}
		return Missing;
	}
}

namespace GEE::Persistence
{
	bool HasMatchingAsset(const std::filesystem::path& SourceDirectory,
	                      const std::filesystem::path& DestinationDirectory, const Core::FEffectAsset& Asset)
	{
		const std::filesystem::path Source = SourceDirectory / Asset.RelativePath;
		const std::filesystem::path Destination = DestinationDirectory / Asset.RelativePath;
		if (!Private::IsPresent(SourceDirectory / L"assets", true).value_or(false) ||
		    !Private::IsPresent(DestinationDirectory / L"assets", true).value_or(false) ||
		    !Private::IsPresent(Source, false).value_or(false) || !Private::IsPresent(Destination, false).value_or(false))
		{
			return false;
		}
		// 大きな画像やメッシュも一定量ずつ照合し、日時やサイズだけで同一と判断しない。
		std::ifstream Original(Source, std::ios::binary);
		std::ifstream Copy(Destination, std::ios::binary);
		std::array<char, 16384> Left;
		std::array<char, 16384> Right;
		while (Original && Copy)
		{
			Original.read(Left.data(), Left.size());
			Copy.read(Right.data(), Right.size());
			if (Original.gcount() != Copy.gcount() || !std::equal(Left.begin(), Left.begin() + Original.gcount(), Right.begin()))
			{
				return false;
			}
		}
		return Original.eof() && Copy.eof() && !Original.bad() && !Copy.bad();
	}

	bool CopyAsset(const std::filesystem::path& Source, const std::filesystem::path& Directory,
	               const Core::FEffectAsset& Asset)
	{
		const std::filesystem::path Folder = Directory / L"assets";
		std::error_code Error;
		std::filesystem::create_directory(Folder, Error);
		if (Error || !Private::IsPresent(Folder, true).value_or(false))
		{
			return false;
		}
		const std::filesystem::path Destination = Directory / Asset.RelativePath;
		return Destination.parent_path() == Folder &&
		       std::filesystem::copy_file(Source, Destination, std::filesystem::copy_options::none, Error);
	}
}
