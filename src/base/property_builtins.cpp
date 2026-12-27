/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "property_builtins.h"

namespace Vexo {

BasePropertyQuantity::BasePropertyQuantity(PropertyGroup* grp, const TextId& name)
    : Property(grp, name)
{
}

template<> const char PropertyBool::TypeName[] = "Vexo::PropertyBool";
template<> const char GenericProperty<int>::TypeName[] = "Vexo::PropertyInt";
template<> const char GenericProperty<double>::TypeName[] = "Vexo::PropertyDouble";
template<> const char PropertyString::TypeName[] = "Vexo::PropertyString";
template<> const char GenericProperty<CheckState>::TypeName[] = "Vexo::PropertyCheckState";
template<> const char PropertyOccPnt::TypeName[] = "Vexo::PropertyOccPnt";
template<> const char PropertyOccVec::TypeName[] = "Vexo::PropertyOccVec";
template<> const char PropertyOccTrsf::TypeName[] = "Vexo::PropertyOccTrsf";
template<> const char GenericProperty<Quantity_Color>::TypeName[] = "Vexo::PropertyOccColor";
template<> const char GenericProperty<FilePath>::TypeName[] = "Vexo::PropertyFilePath";

} // namespace Vexo
