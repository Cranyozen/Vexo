/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "io_occ_vrml_reader.h"
#include "../base/libfromchars.h"
#include "../base/messenger.h"
#include "../base/occ_progress_indicator.h"
#include "../base/task_progress.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace Vexo::IO {

OccVrmlReader::OccVrmlReader()
    : OccBaseMeshReader(m_reader, true /*recoverNames*/)
{
    // Fixes weird "mirroring" of the loaded model
    m_reader.SetFileLengthUnit(1.);
#if 0
    double scaleFactor = 1.;
    if (!XCAFDoc_DocumentTool::GetLengthUnit(doc, scaleFactor))
        scaleFactor = UnitsMethods::GetCasCadeLengthUnit();
    m_reader.SetSystemLengthUnit(scaleFactor);
#endif
}

std::unique_ptr<PropertyGroup> OccVrmlReader::createProperties(PropertyGroup* parentGroup)
{
    return std::make_unique<OccBaseMeshReaderProperties>(parentGroup);
}

#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 9, 0)
void OccVrmlReader::retryFailedRead(const FilePath& filepath, TaskProgress* progress)
{
    // Older StepUp exports can contain out-of-range ambientIntensity values
    // even in unused materials. OCCT rejects the entire scene in that case.
    std::ifstream input(filepath, std::ios::binary);
    std::stringstream repaired;
    std::string line;
    bool changed = false;
    // OCCT does not parse Switch nodes. For the common multiline form
    // with whichChoice 0, retain only the first Group, never hidden choices.
    enum class SwitchState { Outside, Selector, Choices, First, Copy, Skip };
    SwitchState state = SwitchState::Outside;
    int depth = 0;
    while (std::getline(input, line)) {
        if (TaskProgress::isAbortRequested(progress))
            return;

        const auto first = line.find_first_not_of(" \t\r");
        const auto last = line.find_last_not_of(" \t\r");
        const auto text = first == std::string::npos ? std::string_view{}
                : std::string_view(line).substr(first, last - first + 1);
        // A static preview has no event routes. OCCT also accepts only
        // one URL in some ImageTexture nodes with fallback URLs.
        if (text.substr(0, 6) == "ROUTE ") {
            changed = true;
            continue;
        }
        if (text.substr(0, 5) == "url [" && text.back() == ']') {
            const auto open = text.find('"');
            const auto close = text.find('"', open + 1);
            if (open != std::string_view::npos && close != std::string_view::npos
                    && text.find('"', close + 1) != std::string_view::npos
                    && text.find('\\') == std::string_view::npos) {
                repaired << "url [" << text.substr(open, close - open + 1) << "]\n";
                changed = true;
                continue;
            }
        }
        if (state == SwitchState::Outside && text == "Switch {") {
            state = SwitchState::Selector;
            continue;
        }
        if (state != SwitchState::Outside) {
            if (text.empty() || text.front() == '#')
                continue;
            if (state == SwitchState::Selector) {
                if (text != "whichChoice 0")
                    return;
                state = SwitchState::Choices;
                continue;
            }
            if (state == SwitchState::Choices) {
                if (text != "choice [")
                    return;
                state = SwitchState::First;
                continue;
            }
            if (state == SwitchState::First) {
                if (text != "Group {")
                    return;
                state = SwitchState::Copy;
                changed = true;
            }
            // Do not interpret braces in strings or inline comments.
            if (text.find_first_of("\"#") != std::string_view::npos)
                return;
            depth += int(std::count(text.begin(), text.end(), '{'))
                    - int(std::count(text.begin(), text.end(), '}'));
            if (state == SwitchState::Skip) {
                if (depth < 0) {
                    if (text != "}")
                        return;
                    depth = 0;
                    state = SwitchState::Outside;
                }
                continue;
            }
            if (depth == 0) {
                repaired << "}\n";
                state = SwitchState::Skip;
                continue;
            }
        }

        constexpr std::string_view field = "ambientIntensity";
        const auto start = line.find_first_not_of(" \t");
        if (start != std::string::npos && line.compare(start, field.size(), field) == 0) {
            const auto pos = line.find_first_not_of(" \t", start + field.size());
            if (pos != std::string::npos && pos > start + field.size()) {
                const auto end = line.find_first_of(" \t\r,#}", pos);
                const auto token = std::string_view(line).substr(pos, end - pos);
                double value = 0.;
                const auto result = fromChars(token, value);
                if (result.ec == std::errc() && result.ptr == token.data() + token.size()
                        && std::isfinite(value) && (value < 0. || value > 1.)) {
                    line.replace(pos, token.size(), value < 0. ? "0.0" : "1.0");
                    changed = true;
                }
            }
        }
        repaired << line << '\n';
    }

    if (changed && state == SwitchState::Outside && input.eof() && !input.bad() && repaired.good()) {
        this->messenger()->warning() << "Normalized VRML material or Switch for import";
        auto indicator = makeOccHandle<OccProgressIndicator>(progress);
        m_reader.Perform(repaired, TKernelUtils::start(indicator), filepath.u8string().c_str());
    }
}
#endif

} // namespace Vexo::IO
