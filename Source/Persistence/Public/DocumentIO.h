#pragma once
#include "EffectDocument.h"
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace GEE::Persistence
{
	/** ファイル操作と作品復元の失敗を区別する。 */
	enum class EDocumentError
	{
		FileAccess,
		Syntax,
		DuplicateMember,
		UnsupportedVersion,
		InvalidStructure,
		InvalidDocument,
		UnsafeAsset,
		Conflict,
		Verification,
		Replacement,
		ConflictAfterReplacement,
		BackupCleanup
	};

	/** 作品内の位置またはファイル操作と失敗理由。 */
	struct FDocumentError
	{
		EDocumentError Code;
		std::string Location;
		std::string Reason;
	};

	/** 欠損した素材と参照元。未使用の素材では層一覧は空になる。 */
	struct FMissingAsset
	{
		Core::FAssetId AssetId;
		std::vector<Core::FLayerId> Layers;
	};

	/** 外部変更の比較元。読込または保存成功後の原文をそのまま保持する。 */
	struct FFileSnapshot
	{
		std::filesystem::path Path;
		std::string Bytes;
	};

	/** 次回の上書きに使う比較元と、保存先で欠損している素材。 */
	struct FSaveResult
	{
		FFileSnapshot Snapshot;
		std::vector<FMissingAsset> MissingAssets;
	};

	/** 現在の作品と交換できる検証済みデータと読込元の状態。 */
	struct FLoadedDocument
	{
		Core::FEffectDocument Document;
		FSaveResult File;
	};

	/** 一時領域に作品を復元する。欠損素材は参照を維持して返す。 */
	[[nodiscard]] std::expected<FLoadedDocument, FDocumentError> LoadDocument(
	    const std::filesystem::path& FilePath);
	/**
	 * 比較元を省略した場合は新規保存に限る。置換前の失敗では旧ファイルを維持する。
	 * ConflictAfterReplacement と BackupCleanup では保存先は更新済み。
	 * Location に残した退避名を返すため、再保存前に両方の内容を確認する。
	 */
	[[nodiscard]] std::expected<FSaveResult, FDocumentError> SaveDocument(const Core::FEffectDocument& Document,
	                                                                      const std::filesystem::path& FilePath,
	                                                                      const FFileSnapshot* Expected = nullptr);
}
