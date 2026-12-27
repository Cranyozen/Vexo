/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include <type_traits>

namespace Vexo {

template<typename Scalar, typename Tag>
class TypedScalar {
public:
    using ScalarType = Scalar;
    static_assert(std::is_scalar_v<Scalar>, "Type T is not scalar");

    TypedScalar() = default;
    explicit TypedScalar(Scalar scalar) : m_scalar(scalar) {}

    Scalar get() const { return m_scalar; }

    bool operator==(const TypedScalar<Scalar, Tag>& other) const {
        return m_scalar == other.m_scalar;
    }

    bool operator!=(const TypedScalar<Scalar, Tag>& other) const {
        return m_scalar != other.m_scalar;
    }

private:
    Scalar m_scalar;
};

} // namespace Vexo
