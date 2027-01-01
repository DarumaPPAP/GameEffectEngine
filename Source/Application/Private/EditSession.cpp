#include "EditSession.h"
#include <algorithm>
#include <atomic>
#include <utility>
#include <variant>

namespace GEE::Application
{
	using namespace Core;
	using namespace Editing;

	namespace
	{
		std::unexpected<FValidationError> Failure(std::string Reason)
		{
			return std::unexpected(FValidationError{"session", std::move(Reason)});
		}
	}

	FEditSession::FEditSession(Persistence::FLoadedDocument Loaded)
	    : State(std::move(Loaded)), Sequence(InitialSequence(State.Document))
	{
		if (!State.File.Snapshot.Path.empty())
		{
			Saved = 0;
		}
	}

	const FEffectDocument& FEditSession::Document() const
	{
		return State.Document;
	}
	const std::filesystem::path& FEditSession::FilePath() const
	{
		return State.File.Snapshot.Path;
	}

	std::expected<std::vector<Persistence::FMissingAsset>, Persistence::FDocumentError> FEditSession::InspectAssets() const
	{
		return Persistence::InspectAssets(State);
	}

	FEditResult FEditSession::ImportImage(FEffectAsset Asset, const std::filesystem::path& Source, EImageSlot Slot)
	{
		if (Selection.size() != 1 || FilePath().empty() || Asset.Kind != EAssetKind::Image)
		{
			return Failure("保存済み作品の一層を選択してください");
		}
		FCommand Assign = FSet{Selection.back(), Slot == EImageSlot::Mask ? "surface.mask" : "surface.image",
		                       "assetId", Asset.AssetId.Value};
		if (Slot == EImageSlot::Noise)
		{
			const FEffectSurface& Surface = std::ranges::find(Document().Layers, Selection.back(), &FEffectLayer::LayerId)->Surface;
			if (Surface.Dissolve)
			{
				Assign = FSet{Selection.back(), "surface.dissolve.noise", "assetId", Asset.AssetId.Value};
			}
			else
			{
				Assign = FSurfaceOptions{Selection.back(), Surface.Sheet, FDissolveSettings{Asset.AssetId, .5, .05, {1, .5, .1}}};
			}
		}
		return ImportAsset(std::move(Asset), Source, Assign);
	}

	FEditResult FEditSession::ImportMesh(FEffectAsset Asset, const std::filesystem::path& Source, FEffectLayer Layer)
	{
		if (FilePath().empty() || Asset.Kind != EAssetKind::Mesh)
		{
			return Failure("保存済みの作品とメッシュが必要です");
		}
		Layer.Shape = FMeshShape{Asset.AssetId};
		return ImportAsset(std::move(Asset), Source, FAdd{std::move(Layer)});
	}

	FEditResult FEditSession::ImportAsset(FEffectAsset Asset, const std::filesystem::path& Source, const FCommand& Assign)
	{
		std::expected<FChanges, FValidationError> Changes =
		    Prepare(Document(), Scope(), EMode::Manual, {&Assign, 1}, Sequence);
		if (!Changes)
		{
			return std::unexpected(Changes.error());
		}
		Changes->ImportedAsset = std::move(Asset);
		// パスと参照、ロックを検査してからファイルを作る。Undo でも素材自体は残す。
		FEditResult Check = Apply(State.Document, *Changes, Locks, false, true);
		if (!Check)
		{
			return Check;
		}
		if (!Persistence::CopyAsset(Source, FilePath().parent_path(), *Changes->ImportedAsset))
		{
			return Failure("ファイルを素材フォルダへコピーできません");
		}
		return Commit(*Changes);
	}

	std::uint64_t FEditSession::Revision() const
	{
		return Version;
	}
	std::size_t FEditSession::UndoCount() const
	{
		return Cursor;
	}
	bool FEditSession::IsDirty() const
	{
		return Saved != Cursor;
	}
	FScope FEditSession::Scope() const
	{
		return {Selection, Locks};
	}

	FEditResult FEditSession::Select(std::vector<FLayerId> Targets)
	{
		for (const FLayerId& Id : Targets)
		{
			if (!std::ranges::contains(Document().Layers, Id, &FEffectLayer::LayerId) ||
			    std::ranges::count(Targets, Id) != 1)
			{
				return Failure("選択IDの重複または対象なし");
			}
		}
		if (Targets != Selection)
		{
			Selection = std::move(Targets);
			CancelDrag();
			Discard();
		}
		return {};
	}

	FEditResult FEditSession::SetLock(FLock Lock, bool bLocked)
	{
		const auto Layer = std::ranges::find(Document().Layers, Lock.Target, &FEffectLayer::LayerId);
		if (Layer == Document().Layers.end() ||
		    (!Lock.Property.empty() &&
		     !std::ranges::contains(Properties(*Layer, Scope()), Lock.Property, &FProperty::Id)))
		{
			return Failure("ロック対象が存在しません");
		}
		if (std::ranges::contains(Locks, Lock) != bLocked)
		{
			if (bLocked)
			{
				Locks.push_back(std::move(Lock));
			}
			else
			{
				std::erase(Locks, Lock);
			}
			CancelDrag();
			Discard();
		}
		return {};
	}

	FEditResult FEditSession::CheckAssets(const FChanges& Changes, bool bProposal) const
	{
		std::vector<FAssetId> Required;
		if (Changes.Surface && Changes.Surface->After.Dissolve &&
		    Changes.Surface->After.Dissolve != Changes.Surface->Before.Dissolve)
		{
			Required.push_back(Changes.Surface->After.Dissolve->NoiseId);
		}
		for (const FFieldChange& Change : Changes.Fields)
		{
			if (Change.After.Unit == "assetId" && std::holds_alternative<std::string>(Change.After.Value))
			{
				Required.push_back({std::get<std::string>(Change.After.Value)});
			}
		}
		for (const FLayerChange& Change : Changes.Layers)
		{
			if (!Change.bAdded)
			{
				continue;
			}
			const FEffectSurface& Surface = Change.Layer.Surface;
			if (Surface.ImageId)
			{
				Required.push_back(*Surface.ImageId);
			}
			if (Surface.MaskId)
			{
				Required.push_back(*Surface.MaskId);
			}
			if (Surface.Dissolve)
			{
				Required.push_back(Surface.Dissolve->NoiseId);
			}
			if (const FMeshShape* Mesh = std::get_if<FMeshShape>(&Change.Layer.Shape))
			{
				Required.push_back(Mesh->AssetId);
			}
		}
		if (Required.empty())
		{
			return {};
		}
		const std::expected<std::vector<Persistence::FMissingAsset>, Persistence::FDocumentError> Missing = InspectAssets();
		if (!Missing)
		{
			return Failure(Missing.error().Reason);
		}
		for (const FAssetId& Id : Required)
		{
			if ((bProposal && !std::ranges::contains(Request->Allowed, Id)) ||
			    std::ranges::contains(*Missing, Id, &Persistence::FMissingAsset::AssetId))
			{
				return Failure("未許可または欠損した素材: " + Id.Value);
			}
		}
		return {};
	}

	void FEditSession::Advance()
	{
		++Version;
		CancelDrag();
		Discard();
		std::erase_if(Selection,
		              [&](const FLayerId& Id)
		              {
			              return !std::ranges::contains(Document().Layers, Id, &FEffectLayer::LayerId);
		              });
	}

	FEditResult FEditSession::Commit(FChanges& Changes)
	{
		if (Changes.IsEmpty())
		{
			return {};
		}
		FEditResult Result = Apply(State.Document, Changes, Locks, false);
		if (!Result)
		{
			return Result;
		}
		if (Saved && *Saved > Cursor)
		{
			Saved.reset();
		}
		History.resize(Cursor);
		if (!Changes.Layers.empty())
		{
			Selection.clear();
			for (const FLayerChange& Change : Changes.Layers)
			{
				if (Change.bAdded)
				{
					Selection.push_back(Change.Layer.LayerId);
				}
			}
		}
		History.push_back(std::move(Changes));
		++Cursor;
		Advance();
		return {};
	}

	FEditResult FEditSession::Edit(std::span<const FCommand> Commands)
	{
		std::expected<FChanges, FValidationError> Changes =
		    Prepare(Document(), Scope(), EMode::Manual, Commands, Sequence);
		if (!Changes)
		{
			return std::unexpected(Changes.error());
		}
		const FEditResult Assets = CheckAssets(*Changes, false);
		if (!Assets)
		{
			return Assets;
		}
		return Commit(*Changes);
	}

	FEditResult FEditSession::Undo()
	{
		if (!Cursor)
		{
			return Failure("取り消せる変更がありません");
		}
		FEditResult Result = Apply(State.Document, History[Cursor - 1], Locks, true);
		if (Result)
		{
			--Cursor;
			Advance();
		}
		return Result;
	}

	FEditResult FEditSession::Redo()
	{
		if (Cursor == History.size())
		{
			return Failure("やり直せる変更がありません");
		}
		FEditResult Result = Apply(State.Document, History[Cursor], Locks, false);
		if (Result)
		{
			++Cursor;
			Advance();
		}
		return Result;
	}

	FEditResult FEditSession::BeginDrag()
	{
		if (Drag)
		{
			return Failure("仮操作中です");
		}
		Drag.emplace();
		return {};
	}

	FEditResult FEditSession::UpdateDrag(std::span<const FCommand> Commands)
	{
		if (!Drag)
		{
			return Failure("仮操作が失効しています");
		}
		Drag.emplace();
		std::expected<FChanges, FValidationError> Changes =
		    Prepare(Document(), Scope(), EMode::Manual, Commands, Sequence);
		if (!Changes)
		{
			return std::unexpected(Changes.error());
		}
		FEditResult Result = CheckAssets(*Changes, false);
		if (Result)
		{
			Result = Apply(State.Document, *Changes, Locks, false, true);
		}
		if (Result)
		{
			Drag = std::move(*Changes);
		}
		return Result;
	}

	const FChanges* FEditSession::Candidate(bool bDrag) const
	{
		if (bDrag)
		{
			return Drag ? &*Drag : nullptr;
		}
		return Request && Request->Changes ? &*Request->Changes : nullptr;
	}

	std::expected<FEffectDocument, FValidationError> FEditSession::Preview(bool bDrag) const
	{
		const FChanges* Changes = Candidate(bDrag);
		if (!Changes)
		{
			return Failure("候補がありません");
		}
		FEffectDocument Copy = Document();
		const FEditResult Result = Apply(Copy, *Changes, Locks, false);
		if (!Result)
		{
			return std::unexpected(Result.error());
		}
		return Copy;
	}

	FEditResult FEditSession::CommitDrag()
	{
		if (!Drag)
		{
			return Failure("仮操作が失効しています");
		}
		FChanges Changes = std::move(*Drag);
		CancelDrag();
		const FEditResult Assets = CheckAssets(Changes, false);
		if (!Assets)
		{
			return Assets;
		}
		return Commit(Changes);
	}
	void FEditSession::CancelDrag()
	{
		Drag.reset();
	}

	std::expected<std::string, FValidationError> FEditSession::BeginRequest(EMode Mode,
	                                                                        std::vector<FAssetId> Allowed)
	{
		if (Request)
		{
			return Failure("未完了の依頼があります");
		}
		if (!((Mode == EMode::Create && Document().Layers.empty()) ||
		      (Mode == EMode::Edit && !Selection.empty())))
		{
			return Failure("依頼範囲が不正です");
		}
		// 再読込をまたいでも同一プロセス内で応答先を取り違えない。
		static std::atomic<std::uint64_t> NextRequest = 0;
		Request.emplace(FRequest{"r" + std::to_string(++NextRequest), Mode, std::move(Allowed), {}});
		return Request->Id;
	}

	FEditResult FEditSession::Propose(const std::string& RequestId, std::span<const FCommand> Commands)
	{
		if (!Request || Request->Id != RequestId)
		{
			return Failure("依頼が失効しています");
		}
		if (Request->Changes)
		{
			return Failure("提案を受理済みです");
		}
		std::expected<FChanges, FValidationError> Changes =
		    Prepare(Document(), Scope(), Request->Mode, Commands, Sequence);
		if (!Changes || Changes->IsEmpty())
		{
			Discard();
			if (!Changes)
			{
				return std::unexpected(Changes.error());
			}
			return Failure("変更がありません");
		}
		FEditResult Result = CheckAssets(*Changes, true);
		if (Result)
		{
			Result = Apply(State.Document, *Changes, Locks, false, true);
		}
		if (!Result)
		{
			Discard();
			return Result;
		}
		Request->Changes = std::move(*Changes);
		return {};
	}

	FEditResult FEditSession::Accept(const std::string& RequestId)
	{
		if (!Request || Request->Id != RequestId || !Request->Changes)
		{
			return Failure("提案が未受理または失効しています");
		}
		if (Drag)
		{
			return Failure("仮操作中です");
		}
		FChanges Changes = std::move(*Request->Changes);
		const FEditResult Assets = CheckAssets(Changes, true);
		Discard();
		if (!Assets)
		{
			return Assets;
		}
		return Commit(Changes);
	}

	void FEditSession::Discard()
	{
		Request.reset();
	}

	std::expected<void, Persistence::FDocumentError> FEditSession::Save(const std::filesystem::path& Path)
	{
		const Persistence::FFileSnapshot& Snapshot = State.File.Snapshot;
		const bool bOverwrite = Path.empty() || Path == Snapshot.Path;
		if (!bOverwrite && !Snapshot.Path.empty() && Path.parent_path() != Snapshot.Path.parent_path())
		{
			// 別名保存後も履歴を保持するため、取り消し中の取込も同じ素材へ戻せることを確認する。
			const std::filesystem::path Source = Snapshot.Path.parent_path();
			const std::filesystem::path Destination = Path.parent_path();
			const auto Matches = [&](const FEffectAsset& Asset)
			{
				return Persistence::HasMatchingAsset(Source, Destination, Asset);
			};
			for (const FEffectAsset& Asset : Document().Assets)
			{
				if (!Matches(Asset))
				{
					return std::unexpected(Persistence::FDocumentError{Persistence::EDocumentError::SaveAsAssetMismatch,
					    Asset.RelativePath, "別名保存先に元と同じ素材が必要です"});
				}
			}
			for (std::size_t Index = Cursor; Index < History.size(); ++Index)
			{
				const std::optional<FEffectAsset>& Asset = History[Index].ImportedAsset;
				if (Asset && !Matches(*Asset))
				{
					return std::unexpected(Persistence::FDocumentError{Persistence::EDocumentError::SaveAsAssetMismatch,
					    Asset->RelativePath, "別名保存先にやり直し用の素材が必要です"});
				}
			}
		}
		std::expected<Persistence::FSaveResult, Persistence::FDocumentError> Result = Persistence::SaveDocument(
		    Document(), bOverwrite ? Snapshot.Path : Path, bOverwrite ? &Snapshot : nullptr);
		if (!Result)
		{
			return std::unexpected(Result.error());
		}
		State.File = std::move(*Result);
		Saved = Cursor;
		return {};
	}
}
