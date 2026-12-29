#include "FileReplacement.h"
#include "DocumentJson.h"
#include <Windows.h>
#include <objbase.h>
#include <array>
#include <memory>
#include <string>
#include <utility>

namespace GEE::Persistence::Private
{
	namespace
	{
		using FFileHandle = std::unique_ptr<void, decltype(&CloseHandle)>;

		FDocumentError FileError(const char* Operation, DWORD Code)
		{
			return {EDocumentError::FileAccess, Operation, "Windowsエラー " + std::to_string(Code)};
		}

		struct FTemporaryFile
		{
			std::filesystem::path Path;

			~FTemporaryFile()
			{
				if (!Path.empty())
				{
					DeleteFileW(Path.c_str());
				}
			}
		};
	}

	static std::expected<std::string, FDocumentError> ReadHandleBytes(HANDLE Handle)
	{
		std::string Bytes;
		std::array<char, 32768> Buffer;
		for (;;)
		{
			DWORD Count = 0;
			if (!ReadFile(Handle, Buffer.data(), static_cast<DWORD>(Buffer.size()), &Count, nullptr))
			{
				return std::unexpected(FileError("Read", GetLastError()));
			}
			if (!Count)
			{
				return Bytes;
			}
			Bytes.append(Buffer.data(), Count);
		}
	}

	std::expected<std::string, FDocumentError> ReadFileBytes(const std::filesystem::path& Path)
	{
		HANDLE Raw = CreateFileW(Path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
		                         FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
		if (Raw == INVALID_HANDLE_VALUE)
		{
			return std::unexpected(FileError("Open", GetLastError()));
		}
		FFileHandle Handle(Raw, CloseHandle);
		return ReadHandleBytes(Handle.get());
	}

	std::expected<void, FDocumentError> WriteAndReplace(const FFileSnapshot& Output, const FFileSnapshot* Expected,
	                                                    const Core::FEffectDocument& Ordered)
	{
		GUID Id{};
		wchar_t Name[40]{};
		if (FAILED(CoCreateGuid(&Id)) || !StringFromGUID2(Id, Name, 40))
		{
			return std::unexpected(FDocumentError{EDocumentError::FileAccess, "/", "一時名を作成できません"});
		}
		const std::filesystem::path Directory = Output.Path.parent_path();
		std::filesystem::path TempPath = Directory / (std::wstring(Name) + L".tmp");
		const std::filesystem::path Backup = Directory / (std::wstring(Name) + L".bak");
		HANDLE Raw =
		    CreateFileW(TempPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (Raw == INVALID_HANDLE_VALUE)
		{
			return std::unexpected(FileError("Create", GetLastError()));
		}
		FTemporaryFile Temp{std::move(TempPath)};
		FFileHandle Handle(Raw, CloseHandle);
		std::size_t Offset = 0;
		while (Offset < Output.Bytes.size())
		{
			const std::size_t Remaining = Output.Bytes.size() - Offset;
			const DWORD Length = static_cast<DWORD>(Remaining > 65536 ? 65536 : Remaining);
			DWORD Written = 0;
			if (!WriteFile(Handle.get(), Output.Bytes.data() + Offset, Length, &Written, nullptr) || !Written)
			{
				return std::unexpected(FileError("Write", GetLastError()));
			}
			Offset += Written;
		}
		if (!FlushFileBuffers(Handle.get()))
		{
			return std::unexpected(FileError("Flush", GetLastError()));
		}
		if (!CloseHandle(Handle.release()))
		{
			return std::unexpected(FileError("Close", GetLastError()));
		}
		{
			std::expected<std::string, FDocumentError> Bytes = ReadFileBytes(Temp.Path);
			if (!Bytes || *Bytes != Output.Bytes)
			{
				return std::unexpected(
				    FDocumentError{EDocumentError::Verification, "/", "一時ファイルの内容が一致しません"});
			}
			std::expected<Core::FEffectDocument, FDocumentError> Verified = ReadDocumentJson(*Bytes);
			if (!Verified || *Verified != Ordered)
			{
				return std::unexpected(
				    FDocumentError{EDocumentError::Verification, "/", "保存値を復元できません"});
			}
		}
		if (!Expected)
		{
			// 新規保存は存在確認と作成の間に現れたファイルも上書きしない。
			if (!MoveFileExW(Temp.Path.c_str(), Output.Path.c_str(), MOVEFILE_WRITE_THROUGH))
			{
				const DWORD Code = GetLastError();
				if (Code == ERROR_ALREADY_EXISTS || Code == ERROR_FILE_EXISTS)
				{
					return std::unexpected(
					    FDocumentError{EDocumentError::Conflict, "/", "保存先が既に存在します"});
				}
				return std::unexpected(FileError("Move", Code));
			}
			Temp.Path.clear();
			return {};
		}
		if (const std::expected<std::string, FDocumentError> Before = ReadFileBytes(Output.Path);
		    !Before || *Before != Expected->Bytes)
		{
			return std::unexpected(
			    FDocumentError{EDocumentError::Conflict, "/", "保存先が変更・削除されたか使用中です"});
		}
		// 比較と置換は一命令にはならない。実際に置換した版も退避して照合し、競合した原文を消さない。
		if (!ReplaceFileW(Output.Path.c_str(), Temp.Path.c_str(), Backup.c_str(), 0, nullptr, nullptr))
		{
			const DWORD Code = GetLastError();
			if (Code == ERROR_UNABLE_TO_MOVE_REPLACEMENT_2)
			{
				return std::unexpected(FDocumentError{EDocumentError::OriginalMovedToBackup, Backup.filename().string(),
				                                      "置換に失敗しました。退避した旧版と保存先を確認してください"});
			}
			return std::unexpected(
			    FDocumentError{EDocumentError::Replacement, "/", "置換できません: " + std::to_string(Code)});
		}
		Temp.Path.clear();
		// 照合後に同名の別ファイルを削除しないよう、同じハンドルで比較と削除を行う。
		HANDLE BackupRaw = CreateFileW(Backup.c_str(), GENERIC_READ | DELETE, FILE_SHARE_READ, nullptr,
		                               OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
		if (BackupRaw == INVALID_HANDLE_VALUE)
		{
			return std::unexpected(FDocumentError{EDocumentError::ConflictAfterReplacement, Backup.filename().string(),
			                                      "保存先は更新済みです。退避した旧版を確認できません"});
		}
		FFileHandle BackupHandle(BackupRaw, CloseHandle);
		const std::expected<std::string, FDocumentError> Replaced = ReadHandleBytes(BackupHandle.get());
		if (!Replaced || *Replaced != Expected->Bytes)
		{
			return std::unexpected(FDocumentError{EDocumentError::ConflictAfterReplacement, Backup.filename().string(),
			                                      Replaced ? "保存先は更新済みです。退避した旧版に外部変更があります"
			                                               : "保存先は更新済みです。退避した旧版を読み取れません"});
		}
		FILE_DISPOSITION_INFO Disposition{TRUE};
		if (!SetFileInformationByHandle(BackupHandle.get(), FileDispositionInfo, &Disposition, sizeof(Disposition)))
		{
			return std::unexpected(FDocumentError{EDocumentError::BackupCleanup, Backup.filename().string(),
			                                      "保存は完了しましたが退避ファイルを削除できません"});
		}
		return {};
	}
}
