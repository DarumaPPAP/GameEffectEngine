#pragma once

// 追加試験で WindowsFileReplacement.cpp にだけ /FI で読み込ませる。
#include <Windows.h>

namespace GEE::Tests
{
	BOOL WINAPI ReplaceWithExternalEdit(LPCWSTR Destination, LPCWSTR Temporary, LPCWSTR Backup, DWORD Flags,
	                                    LPVOID Exclude, LPVOID Reserved);
}

#define ReplaceFileW GEE::Tests::ReplaceWithExternalEdit
