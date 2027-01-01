#include "ReferenceResolution.h"
#include "EffectDocument.h"
#include <string_view>
#include <unordered_map>
#include <vector>

namespace GEE::Core::Private
{
	bool IsValidId(const std::string& Id)
	{
		return !Id.empty() && Id.front() >= 'a' && Id.front() <= 'z' &&
		       Id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == std::string::npos;
	}

	static bool HasName(const std::string& Name)
	{
		// UTF-8 の全角空白や改行区切りも表示名には数えない。
		std::string_view Remaining = Name;
		while (!Remaining.empty())
		{
			const std::size_t Start = Remaining.find_first_not_of(" \t\r\n\v\f");
			if (Start == std::string_view::npos)
			{
				return false;
			}
			Remaining.remove_prefix(Start);
			if (Remaining.starts_with("\u0085") || Remaining.starts_with("\u00a0"))
			{
				Remaining.remove_prefix(2);
			}
			else if ((Remaining.size() >= 3 && Remaining.substr(0, 3) >= "\u2000" &&
			          Remaining.substr(0, 3) <= "\u200a") ||
			         Remaining.starts_with("\u1680") || Remaining.starts_with("\u2028") ||
			         Remaining.starts_with("\u2029") || Remaining.starts_with("\u202f") ||
			         Remaining.starts_with("\u205f") || Remaining.starts_with("\u3000"))
			{
				Remaining.remove_prefix(3);
			}
			else
			{
				return true;
			}
		}
		return false;
	}

	std::expected<void, FValidationError> ResolveReferences(const FEffectDocument& Document)
	{
		if (!IsValidId(Document.DocumentId.Value) || !HasName(Document.Name))
		{
			return std::unexpected(FValidationError{"/", "作品IDまたは名前が不正です"});
		}
		std::unordered_map<std::string, EAssetKind> Assets;
		for (std::size_t Index = 0; Index < Document.Assets.size(); ++Index)
		{
			const FEffectAsset& Asset = Document.Assets[Index];
			const std::string& Id = Asset.AssetId.Value;
			if (!IsValidId(Id) || !HasName(Asset.Name) || !Assets.emplace(Id, Asset.Kind).second ||
			    Asset.RelativePath != "assets/" + Id + (Asset.Kind == EAssetKind::Image ? ".png" : ".obj"))
			{
				return std::unexpected(FValidationError{"/assets/" + std::to_string(Index),
				                                        "素材IDの重複または名前・パスの不正: " + Id});
			}
		}
		const std::size_t Count = Document.Layers.size();
		std::unordered_map<std::string, std::size_t> Indices;
		for (std::size_t Index = 0; Index < Count; ++Index)
		{
			const FEffectLayer& Layer = Document.Layers[Index];
			if (!IsValidId(Layer.LayerId.Value) || !HasName(Layer.Name) ||
			    !Indices.emplace(Layer.LayerId.Value, Index).second)
			{
				return std::unexpected(FValidationError{"/layers/" + std::to_string(Index),
				                                        "層IDの重複または名前の不正: " + Layer.LayerId.Value});
			}
		}
		// 親と帯の参照を一つのグラフで検査し、深い階層でも再帰しない。
		std::vector<std::vector<std::size_t>> Dependents(Count);
		std::vector<std::size_t> Pending(Count);
		std::vector<std::size_t> Ready;
		for (std::size_t Index = 0; Index < Count; ++Index)
		{
			const FEffectLayer& Layer = Document.Layers[Index];
			const std::string Location = "/layers/" + std::to_string(Index);
			const auto CanResolve = [&](const FLayerId& Id)
			{
				const auto Found = Indices.find(Id.Value);
				if (Found == Indices.end())
				{
					return false;
				}
				Dependents[Found->second].push_back(Index);
				++Pending[Index];
				return true;
			};
			if (Layer.ParentLayerId && !CanResolve(*Layer.ParentLayerId))
			{
				return std::unexpected(
				    FValidationError{Location + "/parent", "親が存在しません: " + Layer.ParentLayerId->Value, Layer.LayerId});
			}
			if (const FRibbonShape* Ribbon = std::get_if<FRibbonShape>(&Layer.Shape))
			{
				const FRibbonEnds* Ends = std::get_if<FRibbonEnds>(&Ribbon->Source);
				const FRibbonHistory* History = std::get_if<FRibbonHistory>(&Ribbon->Source);
				if ((Ends && (!CanResolve(Ends->StartLayerId) || !CanResolve(Ends->EndLayerId))) ||
				    (History && !CanResolve(History->TargetLayerId)))
				{
					return std::unexpected(
					    FValidationError{Location + "/shape/source", "帯の参照先が存在しません", Layer.LayerId});
				}
			}
			if (Pending[Index] == 0)
			{
				Ready.push_back(Index);
			}
			const auto HasAsset = [&](const FAssetId& Id, EAssetKind Kind)
			{
				const auto Found = Assets.find(Id.Value);
				return Found != Assets.end() && Found->second == Kind;
			};
			const FEffectSurface& Surface = Layer.Surface;
			const FMeshShape* Mesh = std::get_if<FMeshShape>(&Layer.Shape);
			if (Mesh && !HasAsset(Mesh->AssetId, EAssetKind::Mesh))
			{
				return std::unexpected(FValidationError{Location + "/shape/asset", "メッシュ参照が不正です"});
			}
			if ((Surface.ImageId && !HasAsset(*Surface.ImageId, EAssetKind::Image)) ||
			    (Surface.MaskId && !HasAsset(*Surface.MaskId, EAssetKind::Image)) ||
			    (Surface.Dissolve && !HasAsset(Surface.Dissolve->NoiseId, EAssetKind::Image)))
			{
				return std::unexpected(FValidationError{Location + "/surface", "画像参照が不正です"});
			}
		}
		for (std::size_t Index = 0; Index < Ready.size(); ++Index)
		{
			for (std::size_t Child : Dependents[Ready[Index]])
			{
				if (--Pending[Child] == 0)
				{
					Ready.push_back(Child);
				}
			}
		}
		for (std::size_t Index = 0; Index < Count; ++Index)
		{
			if (Pending[Index])
			{
				return std::unexpected(
				    FValidationError{"/layers/" + std::to_string(Index), "循環する層参照に依存しています"});
			}
		}
		return {};
	}
}
