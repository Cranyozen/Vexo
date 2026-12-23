#pragma once

#include "../base/caf_utils.h"
#include "../base/filepath.h"
#include "../base/text_name.h"
#include "../base/xcaf.h"
#include <TDataStd_Name.hxx>
#include <TDF_ChildIterator.hxx>
#include <TDF_LabelMap.hxx>
#include <TDF_LabelSequence.hxx>
#include <fstream>
#include <optional>

namespace Vexo::IO::Private {

// Some readers widen individual bytes into UTF-16. Only reinterpret these
// when the bytes and file agree on the encoding.
inline void recoverTextNames(const TDF_LabelSequence& roots, const FilePath& path)
{
    std::optional<TextEncoding> encoding;
    TDF_LabelMap visited;
    auto visit = [&](auto& self, const TDF_Label& label) -> void {
        if (label.IsNull() || !visited.Add(label))
            return;

        const auto& name = CafUtils::labelAttrStdName(label);
        bool candidate = false;
        for (int i = 1; i <= name.Length(); ++i) {
            if (name.Value(i) > 255) {
                candidate = false;
                break;
            }
            candidate |= name.Value(i) >= 128;
        }
        if (candidate && !encoding.has_value()) {
            std::ifstream input(path, std::ios::binary);
            encoding = detectTextEncoding(input);
        }
        if (candidate) {
            std::string bytes;
            for (int i = 1; i <= name.Length(); ++i)
                bytes.push_back(static_cast<char>(name.Value(i)));

            std::istringstream input(bytes);
            if (detectTextEncoding(input) == *encoding) {
                const auto decoded = decodeTextName(bytes);
                if (decoded != bytes || *encoding == TextEncoding::Utf8)
                    TDataStd_Name::Set(label, to_OccExtString(decoded));
            }
        }

        if (XCaf::isShapeReference(label))
            self(self, XCaf::shapeReferred(label));
        for (TDF_ChildIterator it(label); it.More(); it.Next())
            self(self, it.Value());
    };
    for (const auto& root : roots)
        visit(visit, root);
}

} // namespace Vexo::IO::Private
