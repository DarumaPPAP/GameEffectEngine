#include "Edit.h"
#include "Properties.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace GEE::Editing
{
	using namespace Core;
	namespace
	{
		using FIdMap = std::unordered_map<std::string, FLayerId>;

		std::unexpected<FValidationError> Reject(std::size_t Index, std::string Reason)
		{
			return std::unexpected(FValidationError{"/operations/" + std::to_string(Index), std::move(Reason)});
		}

		bool IsValidId(std::string_view Id)
		{
			return !Id.empty() && Id.front() >= 'a' && Id.front() <= 'z' &&
			       Id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == std::string_view::npos;
		}

		std::string Issue(FIdSequence& Sequence)
		{
			std::string Id;
			do
			{
				Id = "gee_" + std::to_string(++Sequence.Next);
			} while (Sequence.Reserved.contains(Id));
			return Id;
		}

		bool Remap(FEffectLayer& Layer, const FIdMap& Ids, const FEffectDocument& Document)
		{
			bool bResolved = true;
			const auto Replace = [&](FLayerId& Id)
			{
				const auto Found = Ids.find(Id.Value);
				if (Found != Ids.end())
				{
					Id = Found->second;
				}
				else if (!std::ranges::contains(Document.Layers, Id, &FEffectLayer::LayerId))
				{
					bResolved = false;
				}
			};
			if (Layer.ParentLayerId)
			{
				Replace(*Layer.ParentLayerId);
			}
			if (FRibbonShape* Ribbon = std::get_if<FRibbonShape>(&Layer.Shape))
			{
				if (FRibbonEnds* Ends = std::get_if<FRibbonEnds>(&Ribbon->Source))
				{
					Replace(Ends->StartLayerId);
					Replace(Ends->EndLayerId);
				}
				if (FRibbonHistory* History = std::get_if<FRibbonHistory>(&Ribbon->Source))
				{
					Replace(History->TargetLayerId);
				}
			}
			return bResolved;
		}
		void ReserveLayer(FIdSequence& Sequence, const FEffectLayer& Layer)
		{
			if (Layer.LayerId.Value.starts_with("gee_"))
			{
				Sequence.Reserved.insert(Layer.LayerId.Value);
			}
			for (const FEffectTrack& Track : Layer.Tracks)
			{
				for (const FEffectKey& Key : Track.Keys)
				{
					if (Key.KeyId.Value.starts_with("gee_"))
					{
						Sequence.Reserved.insert(Key.KeyId.Value);
					}
				}
			}
		}

		std::expected<FChanges, FValidationError> InsertLayers(const FEffectDocument& Document, FScope Scope,
		                                                       std::span<const FCommand> Commands,
		                                                       FIdSequence& Sequence)
		{
			FChanges Changes;
			FIdMap Ids;
			std::size_t Index = 0;
			if (!Scope.Selection.empty())
			{
				const auto Primary =
				    std::ranges::find(Document.Layers, Scope.Selection.back(), &FEffectLayer::LayerId);
				if (Primary == Document.Layers.end())
				{
					return Reject(0, "選択層が存在しません");
				}
				Index = static_cast<std::size_t>(Primary - Document.Layers.begin());
			}
			const bool bCopy = std::holds_alternative<FDuplicate>(Commands.front());
			if (bCopy)
			{
				if (Commands.size() != 1 || Scope.Selection.empty())
				{
					return Reject(0, "複製には選択が必要です");
				}
				for (const FEffectLayer& Layer : Document.Layers)
				{
					if (std::ranges::contains(Scope.Selection, Layer.LayerId))
					{
						Changes.Layers.push_back({Index++, Layer, true});
					}
				}
			}
			else
			{
				for (const FCommand& Command : Commands)
				{
					const FAdd* Add = std::get_if<FAdd>(&Command);
					if (!Add)
					{
						return Reject(Changes.Layers.size(), "追加と他の操作は混在できません");
					}
					Changes.Layers.push_back({Index++, Add->Layer, true});
				}
			}
			for (std::size_t I = 0; I < Changes.Layers.size(); ++I)
			{
				FLayerId& Id = Changes.Layers[I].Layer.LayerId;
				const FLayerId NewId{Issue(Sequence)};
				if (!IsValidId(Id.Value) || !Ids.emplace(Id.Value, NewId).second)
				{
					return Reject(I, "仮IDの不正または重複");
				}
				Id = NewId;
			}
			for (FLayerChange& Change : Changes.Layers)
			{
				if (!Remap(Change.Layer, Ids, Document))
				{
					return Reject(Change.Index, "参照先が存在しません");
				}
				if (!bCopy)
				{
					ReserveLayer(Sequence, Change.Layer);
				}
			}
			return Changes;
		}

		bool IsCompatible(const FProperty& Property, const FSet& Set, EMode Mode)
		{
			if (Property.Unit != Set.Unit || (Mode == EMode::Edit && Property.bKeyed))
			{
				return false;
			}
			if (std::holds_alternative<std::monostate>(Set.Value))
			{
				return Property.bOptional && Mode == EMode::Manual;
			}
			if (Property.bOptional)
			{
				return Property.Type == EValueType::Number ? std::holds_alternative<double>(Set.Value)
				                                           : std::holds_alternative<std::string>(Set.Value);
			}
			if (const EBlendMode* Blend = std::get_if<EBlendMode>(&Set.Value))
			{
				return Mode == EMode::Manual && Property.Type == EValueType::Blend &&
				       (*Blend == EBlendMode::Alpha || *Blend == EBlendMode::Additive);
			}
			if (const EFacing* Facing = std::get_if<EFacing>(&Set.Value))
			{
				return Mode == EMode::Manual && Property.Type == EValueType::Facing &&
				       (*Facing == EFacing::Camera || *Facing == EFacing::Fixed || *Facing == EFacing::Velocity);
			}
			if (!Property.Choices.front().empty())
			{
				const std::string* Choice = std::get_if<std::string>(&Set.Value);
				return Choice && std::ranges::contains(Property.Choices, *Choice);
			}
			return (Mode == EMode::Manual || Property.Type != EValueType::Points) &&
			       Property.Value.index() == Set.Value.index();
		}

		FEditResult ChangeKey(FChanges& Changes, const FEffectLayer& Layer, const std::string& Property,
		                      const FPutKey* Put, const FKeyId& Id, FIdSequence& Sequence, std::size_t Index)
		{
			if (!IsValidId(Id.Value))
			{
				return Reject(Index, "キーIDが不正です");
			}
			const auto Existing = std::ranges::find(Layer.Tracks, Property, &FEffectTrack::PropertyId);
			const bool bNew = Existing == Layer.Tracks.end();
			if (!Put && bNew)
			{
				return Reject(Index, "トラックが存在しません");
			}
			auto Found = std::ranges::find_if(Changes.Tracks,
			                                  [&](const FTrackChange& Change)
			                                  {
				                                  return Change.Target == Layer.LayerId &&
				                                         Change.After.PropertyId == Property;
			                                  });
			if (Found == Changes.Tracks.end())
			{
				std::optional<FProperty> Info = Private::FindProperty(Layer, Property);
				bool bCreate = false;
				if (!Info && bNew && Put)
				{
					FEffectLayer Defaults;
					Defaults.Motion.OffsetMeters.emplace();
					Defaults.Motion.RotationDegrees.emplace();
					Defaults.Motion.Scale = std::array{1., 1., 1.};
					if (Property.starts_with("motion.offset.") || Property.starts_with("motion.scale.") ||
					    Property.starts_with("motion.rotation."))
					{
						Info = Private::FindProperty(Defaults, Property);
						bCreate = true;
					}
				}
				if (!Info)
				{
					return Reject(Index, "対象外の属性です: " + Property);
				}
				const FEffectTrack Empty{Property, Put ? Put->Axis : ETimeAxis::Seconds, {}};
				const FEffectTrack& Before = bNew ? Empty : *Existing;
				Changes.Tracks.push_back({Layer.LayerId, std::string(Info->Unit),
				                          static_cast<std::size_t>(Existing - Layer.Tracks.begin()), Before,
				                          Before, bCreate});
				Found = Changes.Tracks.end() - 1;
			}
			FEffectTrack& Track = Found->After;
			const auto Key = std::ranges::find(Track.Keys, Id, &FEffectKey::KeyId);
			if (Key != Track.Keys.end() && !std::ranges::contains(Found->Before.Keys, Id, &FEffectKey::KeyId))
			{
				return Reject(Index, "新規キーの仮IDが発行済みIDと競合します");
			}
			if (!Put)
			{
				if (Key == Track.Keys.end())
				{
					return Reject(Index, "削除対象のキーが存在しません");
				}
				Track.Keys.erase(Key);
			}
			else
			{
				if (Found->Unit != Put->Unit || Track.TimeAxis != Put->Axis || !std::isfinite(Put->Key.Time))
				{
					return Reject(Index, "キーの単位・時間軸・時刻が不正です");
				}
				if (Key != Track.Keys.end())
				{
					*Key = Put->Key;
				}
				else
				{
					Track.Keys.push_back(Put->Key);
					Track.Keys.back().KeyId.Value = Issue(Sequence);
				}
			}
			return {};
		}
	}

	FIdSequence InitialSequence(const FEffectDocument& Document)
	{
		FIdSequence Sequence;
		for (const FEffectLayer& Layer : Document.Layers)
		{
			ReserveLayer(Sequence, Layer);
		}
		return Sequence;
	}

	bool FChanges::IsEmpty() const
	{
		return Fields.empty() && Tracks.empty() && Layers.empty() && !Order && !Emission && !Surface && !ImportedAsset;
	}

	std::expected<FChanges, FValidationError> Prepare(const FEffectDocument& Document, FScope Scope, EMode Mode,
	                                                  std::span<const FCommand> Commands, FIdSequence& Sequence)
	{
		if (Commands.empty() || (Mode == EMode::Create && !Document.Layers.empty()))
		{
			return Reject(0, "依頼範囲が不正です");
		}
		if (std::holds_alternative<FAdd>(Commands.front()) ||
		    std::holds_alternative<FDuplicate>(Commands.front()))
		{
			if (Mode == EMode::Edit ||
			    (Mode == EMode::Create && !std::holds_alternative<FAdd>(Commands.front())))
			{
				return Reject(0, "追加・複製の権限がありません");
			}
			return InsertLayers(Document, Scope, Commands, Sequence);
		}
		if (Mode == EMode::Create)
		{
			return Reject(0, "新規提案は追加専用です");
		}
		FChanges Changes;
		std::unordered_set<std::string> Removed;
		std::unordered_set<std::string> Modified;
		std::unordered_set<std::string> Fields;
		std::unordered_set<std::string> Tracks;
		std::unordered_set<std::string> Keys;
		for (std::size_t Index = 0; Index < Commands.size(); ++Index)
		{
			const FCommand& Command = Commands[Index];
			const FLayerId* Target = std::visit(
			    [](const auto& Op) -> const FLayerId*
			    {
				    if constexpr (requires { Op.Target; })
				    {
					    return &Op.Target;
				    }
				    else
				    {
					    return nullptr;
				    }
			    },
			    Command);
			if (!Target || !std::ranges::contains(Scope.Selection, *Target))
			{
				return Reject(Index, "選択範囲外です");
			}
			const auto Layer = std::ranges::find(Document.Layers, *Target, &FEffectLayer::LayerId);
			if (Layer == Document.Layers.end())
			{
				return Reject(Index, "層が存在しません: " + Target->Value);
			}
			const std::size_t Position = static_cast<std::size_t>(Layer - Document.Layers.begin());
			if (Removed.contains(Target->Value))
			{
				return Reject(Index, "削除と別の操作が競合します");
			}
			if (std::holds_alternative<FRemove>(Command))
			{
				if (Modified.contains(Target->Value))
				{
					return Reject(Index, "変更した層は同時に削除できません");
				}
				// 適用時の再検査に加えて、提案の拒否理由に削除操作の位置を残す。
				if (Private::IsLocked(Scope.Locks, *Target, {}))
				{
					return Reject(Index, "ロック中です: " + Target->Value);
				}
				Removed.insert(Target->Value);
				Changes.Layers.push_back({Position, *Layer, false});
				continue;
			}
			Modified.insert(Target->Value);
			if (const FSurfaceOptions* Options = std::get_if<FSurfaceOptions>(&Command))
			{
				if (Mode != EMode::Manual || Commands.size() != 1)
				{
					return Reject(Index, "表面設定の切替は手動の単独操作です");
				}
				const FEffectSurface& Before = Layer->Surface;
				if (Before.Sheet != Options->Sheet || Before.Dissolve != Options->Dissolve)
				{
					Changes.Surface = FSurfaceChange{*Options, {*Target, Before.Sheet, Before.Dissolve}};
				}
				continue;
			}
			if (const FReplaceEmission* Replacement = std::get_if<FReplaceEmission>(&Command))
			{
				if (Mode != EMode::Manual || Commands.size() != 1 || Layer->Emission.index() == Replacement->Value.index())
				{
					return Reject(Index, "発生方式の切替は手動の単独操作です");
				}
				Changes.Emission = FEmissionChange{*Replacement, Layer->Emission};
				continue;
			}
			if (const FMove* Move = std::get_if<FMove>(&Command))
			{
				if (Mode != EMode::Manual || Commands.size() != 1 || Move->Index >= Document.Layers.size())
				{
					return Reject(Index, "移動先または範囲が不正です");
				}
				if (Position != Move->Index)
				{
					Changes.Order = FOrderChange{*Move, Position};
				}
				continue;
			}
			const FSet* Set = std::get_if<FSet>(&Command);
			const FPutKey* Put = std::get_if<FPutKey>(&Command);
			const FRemoveKey* Remove = std::get_if<FRemoveKey>(&Command);
			const std::string& Property = Set ? Set->Property : Put ? Put->Property : Remove->Property;
			if (Private::IsLocked(Scope.Locks, *Target, Property))
			{
				return Reject(Index, "ロック中です: " + Target->Value + "/" + Property);
			}
			const std::string Path = Target->Value + "/" + Property;
			if (Set)
			{
				const std::optional<FProperty> Info = Private::FindProperty(*Layer, Property);
				if (Tracks.contains(Path) || !Fields.insert(Path).second || !Info ||
				    !IsCompatible(*Info, *Set, Mode))
				{
					return Reject(Index, "属性・型・単位または操作の組合せが不正です: " + Path);
				}
				// 残存量の単位は依頼時の基準で検査する。基準の変更後に辞書を取り直す。
				if ((Property == "shape.source.limit" || Property == "shape.source.amount") &&
				    Fields.contains(Target->Value + "/shape.source.limit") &&
				    Fields.contains(Target->Value + "/shape.source.amount"))
				{
					return Reject(Index, "残存の基準と残存量は個別に変更してください");
				}
				if (Info->Value != Set->Value)
				{
					Changes.Fields.push_back({*Set, Info->Value});
				}
			}
			else
			{
				const FKeyId& Id = Put ? Put->Key.KeyId : Remove->KeyId;
				if (Fields.contains(Path) || !Keys.insert(Path + "/" + Id.Value).second)
				{
					return Reject(Index, "キー操作が競合します: " + Path);
				}
				Tracks.insert(Path);
				const FEditResult Result = ChangeKey(Changes, *Layer, Property, Put, Id, Sequence, Index);
				if (!Result)
				{
					return std::unexpected(Result.error());
				}
			}
		}
		std::erase_if(Changes.Tracks,
		              [](const FTrackChange& Change)
		              {
			              return Change.Before == Change.After;
		              });
		// 削除で後続の添字がずれないよう、元の末尾から処理する。新規トラックは末尾に追加する。
		std::ranges::sort(Changes.Tracks, std::greater<>{}, &FTrackChange::Index);
		std::ranges::sort(Changes.Layers, std::greater<>{}, &FLayerChange::Index);
		return Changes;
	}
}
