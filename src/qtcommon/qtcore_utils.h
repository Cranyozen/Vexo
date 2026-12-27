/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "../base/global.h"

#include <QtCore/QByteArray>
#include <gsl/span>
#include <string_view>
#include <type_traits>
#include <vector>

// Provides a collection of tools for the QtCore module
namespace Vexo::QtCoreUtils {

// Convenience function over QByteArray::fromRawData() taking a QByteArray object
QByteArray QByteArray_fromRawData(const QByteArray& bytes);

// Convenience function over QByteArray::fromRawData() taking a std::string_view object
QByteArray QByteArray_fromRawData(std::string_view str);

// Convenience function over QByteArray::fromRawData() for text arrays. Use an explicit span for binary data.
template<size_t N>
QByteArray QByteArray_fromRawData(const char (&str)[N])
{
    const size_t length = str[N - 1] == '\0' ? N - 1 : N;
    return QByteArray_fromRawData(std::string_view{str, length});
}

// Convenience function over QByteArray::fromRawData() taking a span of bytes
template<typename ByteType>
QByteArray QByteArray_fromRawData(gsl::span<const ByteType> bytes)
{
    static_assert(sizeof(ByteType) == 1);
    static_assert(std::is_trivially_copyable_v<ByteType>);
    // Safe: char is allowed to alias any object representation
    return QByteArray_fromRawData(
        std::string_view{ reinterpret_cast<const char*>(bytes.data()), bytes.size() } // NOSONAR
    );
}

// Constructs a byte array containing the first 'size' bytes of array 'data'
QByteArray toQByteArray(const char* data, size_t size);

// Converts a span of bytes to QByteArray object
template<typename ByteType>
QByteArray toQByteArray(gsl::span<const ByteType> bytes)
{
    static_assert(sizeof(ByteType) == 1);
    static_assert(std::is_trivially_copyable_v<ByteType>);
    // Safe: char is allowed to alias any object representation
    return toQByteArray(reinterpret_cast<const char*>(bytes.data()), bytes.size()); // NOSONAR
}

// Converts a QByteArray object to std::vector<uint8_t>
std::vector<uint8_t> toStdByteArray(const QByteArray& bytes);

// Converts Vexo::CheckState -> Qt::CheckState
Qt::CheckState toQtCheckState(Vexo::CheckState state);

// Converts Qt::CheckState -> Vexo::CheckState
Vexo::CheckState toCheckState(Qt::CheckState state);

} // namespace Vexo::QtCoreUtils
