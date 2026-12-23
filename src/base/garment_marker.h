#pragma once
#include <Standard_GUID.hxx>

namespace Vexo {
inline const Standard_GUID& garmentMarker()
{
    static const Standard_GUID id("de972031-9a18-4086-8e01-b8761aff79ee");
    return id;
}
}
