// SPDX-License-Identifier: BSD-2-Clause
#pragma once

#include "preview_format.h"
#include <windows.h>
#include <bcrypt.h>
#include <shlobj.h>
#include <climits>
#include <memory>
#include <string>

namespace Vexo::Explorer {

inline std::wstring cacheDirectory()
{
    PWSTR path = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DONT_VERIFY, nullptr, &path)))
        return {};
    std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owner(path, CoTaskMemFree);
    const std::string version = PreviewFormat::version;
    return std::wstring(path) + L"\\Vexo\\Vexo\\cache\\explorer\\"
            + std::wstring(version.begin(), version.end());
}

// Isolated Shell hosts supply an IStream without an absolute path. Check the
// size and full FILETIME first so a cache miss reads no model data. Sample at
// most 12 KiB to distinguish files with identical timestamps and lengths.
inline std::wstring cachePath(IStream* stream, const std::wstring& directory, bool lookup)
{
    STATSTG stat{};
    if (!stream || directory.empty() || FAILED(stream->Stat(&stat, STATFLAG_NONAME)))
        return {};
    const ULONGLONG size = stat.cbSize.QuadPart;
    const ULONGLONG time = (ULONGLONG(stat.mtime.dwHighDateTime) << 32) | stat.mtime.dwLowDateTime;
    if (!size || !time || size > LLONG_MAX)
        return {};

    const auto prefix = directory + L"\\" + std::to_wstring(time) + L"-" + std::to_wstring(size) + L"-";
    if (lookup) {
        WIN32_FIND_DATAW data;
        HANDLE candidate = FindFirstFileW((prefix + L"*.png").c_str(), &data);
        if (candidate == INVALID_HANDLE_VALUE)
            return {};
        FindClose(candidate);
    }

    constexpr ULONG block = 4096;
    BYTE sample[3 * block];
    ULONG length = 0;
    LARGE_INTEGER offset{};
    ULARGE_INTEGER original;
    if (FAILED(stream->Seek(offset, STREAM_SEEK_CUR, &original)))
        return {};
    const bool singleRead = size <= sizeof(sample);
    const ULONG chunk = singleRead ? ULONG(size) : block;
    for (int i = 0; i < (singleRead ? 1 : 3); ++i) {
        offset.QuadPart = (size - chunk) * i / 2;
        ULONG read = 0;
        if (FAILED(stream->Seek(offset, STREAM_SEEK_SET, nullptr))
                || FAILED(stream->Read(sample + length, chunk, &read)) || read != chunk)
            break;
        length += read;
    }
    offset.QuadPart = original.QuadPart;
    if (FAILED(stream->Seek(offset, STREAM_SEEK_SET, nullptr))
            || length != (singleRead ? size : sizeof(sample)))
        return {};

    BYTE hash[32];
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, sample, length, hash, sizeof(hash)) < 0)
        return {};
    constexpr wchar_t digits[] = L"0123456789abcdef";
    std::wstring path = prefix;
    for (BYTE b : hash) {
        path += digits[b >> 4];
        path += digits[b & 15];
    }
    return path + L".png";
}

} // namespace Vexo::Explorer
