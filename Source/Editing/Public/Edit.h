#pragma once
#include "EffectDocument.h"
#include "DocumentValidation.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <variant>
#include <vector>

namespace GEE::Editing
{
	/** 省略可能な参照の解除は空値。型変換や単位変換は行わない。 */
	using FValue = std::variant<std::monostate, bool, std::uint32_t, double, std::string, Core::EBlendMode, Core::EFacing,
	                            std::vector<std::array<double, 3>>>;

	/** 省略時にも保持する属性型。 */
	enum class EValueType
	{
		Boolean,
		Integer,
		Blend,
		Facing,
		Points,
		Number,
		String
	};
	/** 現在の形状・発生方式に存在する項目。単位は静的文字列。 */
	struct FProperty
	{
		std::string Id;
		std::string_view Unit;
		FValue Value;
		std::optional<double> Minimum{};
		std::optional<double> Maximum{};
		bool bExclusiveMinimum = false;
		bool bEditable = false;
		bool bKeyed = false;
		bool bOptional = false;
		EValueType Type{};
		std::array<std::string_view, 2> Choices{};
	};

	/** 空の属性IDは層全体の保護を示す。 */
	struct FLock
	{
		Core::FLayerId Target;
		std::string Property;
		bool operator==(const FLock&) const = default;
	};

	/** 呼出中だけ参照するセッション側の許可範囲。 */
	struct FScope
	{
		std::span<const Core::FLayerId> Selection;
		std::span<const FLock> Locks;
	};

	/** 選択とロックを反映した基準値一覧。 */
	[[nodiscard]] std::vector<FProperty> Properties(const Core::FEffectLayer& Layer, FScope Scope);

	/** 手動は基準値の明示編集。提案ではキー付きの項目を拒否する。 */
	struct FSet
	{
		Core::FLayerId Target;
		std::string Property;
		std::string Unit;
		FValue Value;
	};

	/** 既存キーIDなら更新、新規なら仮IDをセッション内のIDに置換する。 */
	struct FPutKey
	{
		Core::FLayerId Target;
		std::string Property;
		std::string Unit;
		Core::ETimeAxis Axis;
		Core::FEffectKey Key;
	};

	/** 層・属性内でキーを指定する。 */
	struct FRemoveKey
	{
		Core::FLayerId Target;
		std::string Property;
		Core::FKeyId KeyId;
	};

	/** 仮IDを持つ層。まとめて追加する層間の参照も解決する。 */
	struct FAdd
	{
		Core::FEffectLayer Layer;
	};

	/** 参照が残る場合は削除できない。 */
	struct FRemove
	{
		Core::FLayerId Target;
	};

	/** 選択集合を表示順のまま複製する。 */
	struct FDuplicate
	{
	};

	/** 指定層を移動後の添字へ移す。 */
	struct FMove
	{
		Core::FLayerId Target;
		std::size_t Index;
	};

	/** 発生方式を手動で切り替える。既存の放出条件を復元できるよう方式全体を差し替える。 */
	struct FReplaceEmission
	{
		Core::FLayerId Target;
		Core::FEmission Value;
	};

	/** 画像シートと溶解の有無を手動で切り替える。個別の値変更には通常の項目辞書を使う。 */
	struct FSurfaceOptions
	{
		Core::FLayerId Target;
		std::optional<Core::FSpriteSheet> Sheet;
		std::optional<Core::FDissolveSettings> Dissolve;
	};

	/** 追加群、複製、移動はそれぞれ独立した操作。値・キー変更と他層の削除は混在可。 */
	using FCommand = std::variant<FSet, FPutKey, FRemoveKey, FRemove, FAdd, FDuplicate, FMove, FReplaceEmission, FSurfaceOptions>;

	/** 変更の入口に応じて許可する命令を絞る。 */
	enum class EMode
	{
		Manual,
		Edit,
		Create
	};

	/** 一つの属性の置換。 */
	struct FFieldChange
	{
		FSet After;
		FValue Before;
	};

	/** 複数キーの同時移動を一つのトラックにまとめる。空のキー列はトラックなし。 */
	struct FTrackChange
	{
		Core::FLayerId Target;
		std::string Unit;
		std::size_t Index;
		Core::FEffectTrack Before;
		Core::FEffectTrack After;
		bool bCreatedBase = false;
	};

	/** 層配列の挿入・削除位置と復元する値。 */
	struct FLayerChange
	{
		std::size_t Index;
		Core::FEffectLayer Layer;
		bool bAdded;
	};

	/** 表示順の変更。 */
	struct FOrderChange
	{
		FMove After;
		std::size_t Before;
	};

	/** 発生方式と設定の変更前後。 */
	struct FEmissionChange
	{
		FReplaceEmission After;
		Core::FEmission Before;
	};

	/** 表面の任意設定を解除する前の値も保持する。 */
	struct FSurfaceChange
	{
		FSurfaceOptions After;
		FSurfaceOptions Before;
	};

	/** 一括確定・復元する自己完結した差分。 */
	struct FChanges
	{
		std::vector<FFieldChange> Fields;
		std::vector<FTrackChange> Tracks;
		std::vector<FLayerChange> Layers;
		std::optional<FOrderChange> Order;
		std::optional<FEmissionChange> Emission;
		std::optional<FSurfaceChange> Surface;
		std::optional<Core::FEffectAsset> ImportedAsset;
		/** 作品の値と順序を一切変更しないか。 */
		bool IsEmpty() const;
	};

	/** 失敗した操作の位置・理由。複合制約の位置は作品内のパス。 */
	using FEditResult = std::expected<void, Core::FValidationError>;

	/** 読込・追加した作品内の予約名を避けるセッション固有の連番。 */
	struct FIdSequence
	{
		std::uint64_t Next = 0;
		std::unordered_set<std::string> Reserved;
	};
	/** 読み込んだIDを予約する。 */
	[[nodiscard]] FIdSequence InitialSequence(const Core::FEffectDocument& Document);

	/** 操作を照合し差分に変換する。発行した連番は失敗・破棄後も再利用しない。作品の複合制約は Apply
	 * で確認する。 */
	[[nodiscard]] std::expected<FChanges, Core::FValidationError> Prepare(const Core::FEffectDocument& Document,
	                                                                      FScope Scope, EMode Mode,
	                                                                      std::span<const FCommand> Commands,
	                                                                      FIdSequence& Sequence);

	/** 同じ基準版で生成した差分専用。ロックと結果を検査し、失敗時と試行時は値・順序を復元する。配列の参照は失効する。 */
	[[nodiscard]] FEditResult Apply(Core::FEffectDocument& Document, const FChanges& Changes,
	                                std::span<const FLock> Locks, bool bUndo, bool bTrial = false);
}
