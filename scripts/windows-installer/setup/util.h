#pragma once

#include "common.h"

namespace vexo {

enum class UiLanguage { Chinese, English, French };

void SetLanguage(UiLanguage language);
UiLanguage GetLanguage();
const wchar_t* Loc(const wchar_t* zh, const wchar_t* en, const wchar_t* fr);
const wchar_t* LanguageName(UiLanguage language);
const wchar_t* LanguageCode(UiLanguage language);
UiLanguage DetectSystemLanguage();
bool ParseLanguage(const std::wstring& text, UiLanguage& language);
int LanguageIndex(UiLanguage language);

std::wstring Trim(const std::wstring& text);
bool EqualsNoCase(const std::wstring& a, const std::wstring& b);
bool StartsWithNoCase(const std::wstring& text, const std::wstring& prefix);
bool ContainsNoCase(const std::wstring& text, const std::wstring& needle);

std::wstring ModulePath();
std::wstring ModuleDir();
std::wstring KnownFolder(const KNOWNFOLDERID& id);
std::wstring DefaultInstallDir();
std::wstring GetTempDir();
std::wstring JoinPath(const std::wstring& base, const std::wstring& leaf);
std::wstring QuoteArg(const std::wstring& arg);
std::wstring NormalizeDir(const std::wstring& path);
bool SamePath(const std::wstring& a, const std::wstring& b);

bool FileExists(const std::wstring& path);
bool DirExists(const std::wstring& path);
bool IsDirEmpty(const std::wstring& path);
bool IsVexoInstallDir(const std::wstring& path);

bool NormalizeInstallPath(const std::wstring& input, std::wstring& output, std::wstring& error);

std::wstring FormatWin32Error(DWORD code);
std::wstring FormatHResult(HRESULT hr);
std::wstring Timestamp();

void LogInit(const std::wstring& path);
void LogLine(const std::wstring& text);

std::vector<DWORD> FindRunningProcessesInDir(const std::wstring& dir);
bool TerminateProcesses(const std::vector<DWORD>& pids);

bool LaunchProcess(const std::wstring& exe, const std::wstring& arguments, const std::wstring& workingDir);
void ScheduleSelfDelete(const std::wstring& exePath);
void ScheduleDeleteOnReboot(const std::wstring& path);

bool ReadEmbeddedResource(int id, std::vector<unsigned char>& data);
bool WriteAllBytes(const std::wstring& path, const void* data, size_t size);

} // namespace vexo
