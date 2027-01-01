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
		BackupCleanup,
		OriginalMovedToBackup,
		SaveAsAssetMismatch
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
		/** 既存の欠損を新規登録と区別するため、検証済みの相対パスを昇順で保持する。 */
		std::vector<std::string> AssetPaths;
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

	/** 作品と同じ構造規則で、未確定の層またはキーを読む。参照・範囲は編集時に検証する。 */
	[[nodiscard]] std::expected<Core::FEffectLayer, FDocumentError> ReadLayerJson(const std::string& Bytes);
	[[nodiscard]] std::expected<Core::FEffectKey, FDocumentError> ReadKeyJson(const std::string& Bytes);
	/** ファイルや素材パスを含めず、指定した要素だけを書き出す。 */
	[[nodiscard]] std::expected<std::string, FDocumentError> WriteLayerJson(const Core::FEffectLayer& Layer);
	[[nodiscard]] std::expected<std::string, FDocumentError> WriteTrackJson(const Core::FEffectTrack& Track);

	/** 一時領域に作品を復元する。欠損素材は参照を維持して返す。 */
	[[nodiscard]] std::expected<FLoadedDocument, FDocumentError> LoadDocument(
	    const std::filesystem::path& FilePath);
	/** 検証済みの素材が別名保存先にも同じ内容で存在するか確認する。リンクや欠損は認めない。 */
	[[nodiscard]] bool HasMatchingAsset(const std::filesystem::path& SourceDirectory,
	                                    const std::filesystem::path& DestinationDirectory,
	                                    const Core::FEffectAsset& Asset);
	/** 検証済み作品の素材を新規ファイルにコピーする。既存ファイルは上書きしない。 */
	[[nodiscard]] bool CopyAsset(const std::filesystem::path& Source, const std::filesystem::path& Directory,
	                             const Core::FEffectAsset& Asset);
	/** 読込済み作品の素材を再検査する。保存や参照の書き換えは行わない。 */
	[[nodiscard]] std::expected<std::vector<FMissingAsset>, FDocumentError> InspectAssets(
	    const FLoadedDocument& Loaded);
	/**
	 * 比較元には直近の読込・保存結果を変更せずに渡す。省略時は新規保存に限る。
	 * 欠損を許すのは比較元に登録済みの素材だけ。Conflict では置換を実行しない。
	 * OriginalMovedToBackup では置換が失敗し、旧版は退避先にある。
	 * ConflictAfterReplacement（旧版が不一致または照合不能）と
	 * BackupCleanup（旧版が一致し削除に失敗）では本体の置換は成功している。
	 * 上記の退避を伴う3件は Location に保存先と同じフォルダの退避名を返す。
	 * 自動再試行や復元をせず、本体と退避先を確認してから再読込すること。
	 */
	[[nodiscard]] std::expected<FSaveResult, FDocumentError> SaveDocument(const Core::FEffectDocument& Document,
	                                                                      const std::filesystem::path& FilePath,
	                                                                      const FFileSnapshot* Expected = nullptr);
}
