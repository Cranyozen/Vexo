/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "../base/io_reader.h"
#include "../base/property.h"
#include <common/vexo_config.h>

#include <memory>

namespace Vexo::IO {

// Provides factory for Assimp-based Reader objects
class AssimpFactoryReader : public FactoryReader {
public:
    gsl::span<const Format> formats() const override;
    std::unique_ptr<Reader> create(Format format) const override;
    std::unique_ptr<PropertyGroup> createProperties(Format format, PropertyGroup* parentGroup) const override;

    static std::unique_ptr<FactoryReader> create() {
#ifdef VEXO_HAVE_ASSIMP
        return std::make_unique<AssimpFactoryReader>();
#else
        return {};
#endif
    }
};

struct AssimpLib {
    static std::string_view strName() { return "Assimp"; }
#ifdef VEXO_HAVE_ASSIMP
    static std::string_view strVersion();
    static std::string_view strVersionDetails();
#else
    static std::string_view strVersion() { return {}; }
    static std::string_view strVersionDetails() { return {}; }
#endif
};

} // namespace Vexo::IO
