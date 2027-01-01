#pragma once
#include "Edit.h"
#include "DocumentIO.h"
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace GEE::Application
{
	/** PNG の取込先。 */
	enum class EImageSlot
	{
		Image,
		Mask,
		Noise
	};

	/** 検証済みの作品と操作状態を単独所有する。同期呼出専用。参照と範囲は次の変更操作まで有効。 */
	class FEditSession
	{
	  public:
		/** 読込結果を引き取る。検証済み新規作品では File を空にする。 */
		explicit FEditSession(Persistence::FLoadedDocument Loaded);
		FEditSession(const FEditSession&) = delete;
		FEditSession& operator=(const FEditSession&) = delete;
		/** 確定済みの作品だけを返す。 */
		const Core::FEffectDocument& Document() const;
		/** 読込または保存した作品のパス。未保存なら空。 */
		const std::filesystem::path& FilePath() const;
		/** 保存先を基準にリンク・欠損を再検査し、素材読込前に参照範囲を確認する。 */
		[[nodiscard]] std::expected<std::vector<Persistence::FMissingAsset>, Persistence::FDocumentError> InspectAssets() const;
		/** 直近の読込または保存成功時の欠損一覧。次の読込・保存まで有効。 */
		[[nodiscard]] std::span<const Persistence::FMissingAsset> MissingAssetsAtSave() const
		{
			return State.File.MissingAssets;
		}
		/** 検査済みの PNG を素材として登録し、選択層への割当と合わせて一度で取り消せるようにする。 */
		[[nodiscard]] Editing::FEditResult ImportImage(Core::FEffectAsset Asset, const std::filesystem::path& Source,
		                                              EImageSlot Slot = EImageSlot::Image);
		/** 検査済みの OBJ と、その素材を使う層を一度の操作で追加する。 */
		[[nodiscard]] Editing::FEditResult ImportMesh(Core::FEffectAsset Asset, const std::filesystem::path& Source,
		                                             Core::FEffectLayer Layer);
		/** Undo と Redo でも増える版。 */
		std::uint64_t Revision() const;
		/** 取り消せる履歴の件数。 */
		std::size_t UndoCount() const;
		/** 現在の履歴位置は直近の保存位置と異なるか。 */
		bool IsDirty() const;
		/** 選択とロックの読み取り。末尾が主選択。 */
		Editing::FScope Scope() const;
		/** 存在する重複のない層IDに限定する。 */
		[[nodiscard]] Editing::FEditResult Select(std::vector<Core::FLayerId> Targets);
		/** 層または属性のロックを手動で変更する。 */
		[[nodiscard]] Editing::FEditResult SetLock(Editing::FLock Lock, bool bLocked);
		/** 手動操作を一括検査し、差分があれば確定する。 */
		[[nodiscard]] Editing::FEditResult Edit(std::span<const Editing::FCommand> Commands);
		/** 現ロックに抵触したら履歴位置を維持する。 */
		[[nodiscard]] Editing::FEditResult Undo();
		/** 取り消した一件を復元する。 */
		[[nodiscard]] Editing::FEditResult Redo();
		/** 現在の版で仮操作を開始する。 */
		[[nodiscard]] Editing::FEditResult BeginDrag();
		/** 開始時に対する絶対指定で仮変更を置き換える。 */
		[[nodiscard]] Editing::FEditResult UpdateDrag(std::span<const Editing::FCommand> Commands);
		/** 仮操作と比較中の提案のどちらを読むか指定する。候補がなければ nullptr。 */
		const Editing::FChanges* Candidate(bool bDrag) const;
		/** 比較を要求したときだけ、候補を反映した独立の作品を作る。 */
		[[nodiscard]] std::expected<Core::FEffectDocument, Core::FValidationError> Preview(bool bDrag) const;
		/** 仮変更を再検査し一括確定する。 */
		[[nodiscard]] Editing::FEditResult CommitDrag();
		/** 仮操作を破棄する。 */
		void CancelDrag();
		/** 選択内の編集か空作品への追加を開始。許可素材は呼出側が指定する。 */
		[[nodiscard]] std::expected<std::string, Core::FValidationError> BeginRequest(
		    Editing::EMode Mode, std::vector<Core::FAssetId> Allowed = {});
		/** 選択・ロック変更や履歴操作で失効した依頼を識別する。 */
		bool HasRequest(const std::string& Id) const
		{
			return Request && Request->Id == Id;
		}
		/** 提案を検証する。接続やJSONの解釈は含めない。 */
		[[nodiscard]] Editing::FEditResult Propose(const std::string& RequestId,
		                                           std::span<const Editing::FCommand> Commands);
		/** 利用者による採用。仮操作中は保留する。 */
		[[nodiscard]] Editing::FEditResult Accept(const std::string& RequestId);
		/** 許可や共有素材の変更時にも呼び、依頼と提案を失効させる。 */
		void Discard();
		/** 保存先省略は上書き。新しいパスは新規保存。失敗時は未保存状態を維持する。 */
		[[nodiscard]] std::expected<void, Persistence::FDocumentError> Save(
		    const std::filesystem::path& Path = {});

	  private:
		struct FRequest
		{
			std::string Id;
			Editing::EMode Mode;
			std::vector<Core::FAssetId> Allowed;
			std::optional<Editing::FChanges> Changes;
		};
		Editing::FEditResult ImportAsset(Core::FEffectAsset Asset, const std::filesystem::path& Source,
		                                 const Editing::FCommand& Assign);
		Editing::FEditResult Commit(Editing::FChanges& Changes);
		Editing::FEditResult CheckAssets(const Editing::FChanges& Changes, bool bProposal) const;
		void Advance();
		Persistence::FLoadedDocument State;
		std::vector<Core::FLayerId> Selection;
		std::vector<Editing::FLock> Locks;
		std::uint64_t Version = 0;
		Editing::FIdSequence Sequence;
		std::vector<Editing::FChanges> History;
		std::size_t Cursor = 0;
		std::optional<std::size_t> Saved;
		std::optional<Editing::FChanges> Drag;
		std::optional<FRequest> Request;
	};
}
