/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "io_occ_caf.h"
#include "../base/document.h"
#include "../base/brep_utils.h"
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include "../base/occ_progress_indicator.h"
#include "../base/io_system.h"
#include "../base/task_progress.h"
#include "../base/tkernel_utils.h"

#include <Transfer_TransientProcess.hxx>
#include <IGESCAFControl_Reader.hxx>
#include <IGESCAFControl_Writer.hxx>
#include <STEPCAFControl_Reader.hxx>
#include <STEPCAFControl_Writer.hxx>
#include <STEPConstruct_UnitContext.hxx>
#include <StepData_StepModel.hxx>
#include <StepBasic_DerivedUnit.hxx>
#include <StepBasic_DerivedUnitElement.hxx>
#include <StepBasic_MeasureWithUnit.hxx>
#include <StepBasic_MeasureValueMember.hxx>
#include <StepBasic_SiUnitAndMassUnit.hxx>
#include <StepBasic_SiUnitAndLengthUnit.hxx>
#include <StepRepr_MeasureRepresentationItem.hxx>
#include <fstream>
#include <istream>
#include <unordered_map>
#include <vector>
#include <gsl/util>
#include "../base/libfromchars.h"
#include <cmath>
#if OCC_VERSION_HEX >= 0x070900
#include <StepVisual_PresentationLayerAssignment.hxx>
#include <XSControl_WorkSession.hxx>
#include <charconv>
#include <cstring>
#include <string_view>
#endif

namespace Vexo::IO::Private {

namespace {

// NOTE
// Maybe STEP/IGES CAF ReadFile() can be run concurrently(they should)
// But concurrent calls to Transfer() to the same target Document must be serialized

template<typename CafReaderType>
bool cafGenericReadFile(CafReaderType& reader, const FilePath& filepath, TaskProgress* /*progress*/)
{
    //readFile_prepare(reader);
    const IFSelect_ReturnStatus error = reader.ReadFile(filepath.u8string().c_str());
    return error == IFSelect_RetDone;
}

template<typename CafReaderType>
TDF_LabelSequence cafGenericReadTransfer(CafReaderType& reader, DocumentPtr doc, TaskProgress* progress)
{
    auto indicator = makeOccHandle<OccProgressIndicator>(progress);
    const TDF_LabelSequence seqMark = doc->xcaf().topLevelFreeShapes();
    OccHandle<TDocStd_Document> stdDoc = doc;
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 5, 0)
    [[maybe_unused]]const bool okTransfer = reader.Transfer(stdDoc, indicator->Start());
#else
    OccHandle<XSControl_WorkSession> ws = Private::cafWorkSession(reader);
    ws->MapReader()->SetProgress(indicator);
    auto _ = gsl::finally([&]{ ws->MapReader()->SetProgress(nullptr); });
    const bool okTransfer = reader.Transfer(stdDoc);
#endif
    return doc->xcaf().diffTopLevelFreeShapes(seqMark);
}

template<typename CafWriterType>
bool cafGenericWriteTransfer(CafWriterType& writer, gsl::span<const ApplicationItem> appItems, TaskProgress* progress)
{
    auto indicator = makeOccHandle<OccProgressIndicator>(progress);
#if OCC_VERSION_HEX < OCC_VERSION_CHECK(7, 5, 0)
    Private::cafFinderProcess(writer)->SetProgress(indicator);
    auto _ = gsl::finally([&]{ Private::cafFinderProcess(writer)->SetProgress(nullptr); });
#endif

    bool okTransfer = true;
    System::visitUniqueItems(appItems, [&](const ApplicationItem& item) {
        if (!okTransfer)
            return; // Skip if already in error state

        bool okItemTransfer = false;
        if (item.isDocument())
            okItemTransfer = writer.Transfer(item.document());
        else if (item.isDocumentTreeNode())
            okItemTransfer = writer.Transfer(item.documentTreeNode().label());

        if (!okItemTransfer)
            okTransfer = false;
    });

    return okTransfer;
}

} // namespace

bool hasMeshOnlyFaces(gsl::span<const ApplicationItem> items)
{
    auto unsupported = [](const TDF_Label& label) {
        if (!XCaf::isShape(label))
            return false;
        for (TopExp_Explorer it(XCaf::shape(label), TopAbs_FACE); it.More(); it.Next()) {
            if (!BRepUtils::isGeometric(TopoDS::Face(it.Current())))
                return true;
        }
        return false;
    };
    for (const auto& item : items) {
        if (item.isDocument()) {
            const auto doc = item.document();
            for (auto id : doc->allEntityNodeIds()) {
                if (unsupported(doc->modelTreeNodeLabel(id)))
                    return true;
            }
        }
        else if (item.isDocumentTreeNode() && unsupported(item.documentTreeNode().label())) {
            return true;
        }
    }
    return false;
}

std::mutex& cafGlobalMutex()
{
    static std::mutex mutex;
    return mutex;
}

OccHandle<XSControl_WorkSession> cafWorkSession(const STEPCAFControl_Reader& reader) {
    return reader.Reader().WS();
}

OccHandle<XSControl_WorkSession> cafWorkSession(const IGESCAFControl_Reader& reader) {
    return reader.WS();
}

bool cafReadFile(IGESCAFControl_Reader& reader, const FilePath& filepath, TaskProgress* progress) {
    return cafGenericReadFile(reader, filepath, progress);
}

namespace {

#if OCC_VERSION_HEX >= 0x070500 && OCC_VERSION_HEX < 0x070900
// Older STEP readers can discard NUMERIC_MEASURE while retaining its unit
// and entity ID. Revisit the file only when a value was left untyped.
static void recoverNumericMeasures(STEPCAFControl_Reader& reader, const FilePath& path)
{
    const auto model = reader.Reader().StepModel();
    if (!model || !reader.GetMatMode()) return;
    std::unordered_map<int, StepBasic_MeasureWithUnit*> missing;
    for (int i = 1; i <= model->NbEntities(); ++i) {
        const auto item = OccHandle<StepRepr_MeasureRepresentationItem>::DownCast(model->Value(i));
        if (!item || !item->Measure()) continue;
        const auto measure = item->Measure();
        const auto member = measure->ValueComponentMember();
        const int id = model->IdentLabel(item);
        if (id > 0 && member && !member->HasName() && measure->ValueComponent() == 0.
                && measure->UnitComponent().DerivedUnit())
            missing.emplace(id, measure.get());
    }
    if (missing.empty()) return;

    std::ifstream input(path, std::ios::binary);
    std::string record;
    bool quoted = false;
    for (char c; !missing.empty() && input.get(c); ) {
        if (c == '\'') {
            if (quoted && input.peek() == '\'') {
                input.get(); // Escaped apostrophe inside a STEP string
                continue;
            }
            quoted = !quoted;
        }
        else if (quoted) continue;
        if (c == '/' && input.peek() == '*') {
            input.get();
            while (input.get(c) && !(c == '*' && input.peek() == '/')) {}
            input.get();
            continue;
        }
        if (c != ';') {
            // Omit string contents and bound storage for large unrelated lists.
            if (c > ' ' && record.size() < 256) record += c;
            continue;
        }
        std::string_view line(record);
        auto reset = gsl::finally([&] { record.clear(); });
        if (line.empty() || line.front() != '#') continue;
        int id = 0;
        const auto parsed = fromChars(line.substr(1), id);
        if (parsed.ec != std::errc{}) continue;
        const auto it = missing.find(id);
        if (it == missing.end()) continue;
        line.remove_prefix(parsed.ptr - line.data());
        constexpr std::string_view prefix = "=MEASURE_REPRESENTATION_ITEM('',NUMERIC_MEASURE(";
        if (line.substr(0, prefix.size()) != prefix) continue;
        line.remove_prefix(prefix.size());
        if (!line.empty() && line.front() == '+') line.remove_prefix(1);
        double value = 0.;
        const auto number = fromChars(line, value);
        if (number.ec == std::errc{} && std::isfinite(value)
                && line.substr(number.ptr - line.data(), 3) == "),#") {
            it->second->SetValueComponent(value);
            missing.erase(it);
        }
    }
}
#endif

#if OCC_VERSION_HEX >= 0x070900
// Some exporters repeat a multi-megabyte list of references for many layers.
// Intern only byte-identical plain lists within one input block. The layer
// entities, their names and all references TO those entities stay distinct.
class StepLayerLists {
public:
    size_t compact(char* data, size_t size)
    {
        const std::string_view block(data, size);
        std::unordered_map<std::string_view, int> lists;
        std::vector<std::pair<size_t, size_t>> skips;
        for (size_t i = 0; i < size; ++i) {
            const char c = data[i];
            if (m_comment) {
                if (m_prev == '*' && c == '/') m_comment = false;
                m_prev = c;
                continue;
            }
            if (c == '\'') m_string = !m_string;
            if (m_string) continue;
            if (m_prev == '/' && c == '*') m_comment = true;
            const bool record = m_prev == ';' && c == '#';
            if (c > ' ') m_prev = c;
            if (!record) continue;
            int id = 0;
            const auto parsed = std::from_chars(data + i + 1, data + size, id);
            constexpr std::string_view prefix = "=PRESENTATION_LAYER_ASSIGNMENT('";
            const size_t pos = parsed.ptr - data;
            if (parsed.ec != std::errc{} || id <= 0 || block.substr(pos, prefix.size()) != prefix)
                continue;
            const auto nameEnd = block.find('\'', pos + prefix.size());
            if (nameEnd == block.npos || block.substr(nameEnd, 5) != "','',") continue;
            const auto open = block.find_first_not_of(" \r\n\t", nameEnd + 5);
            if (open == block.npos || block[open] != '(') continue;
            const auto end = block.find_first_not_of("0123456789#, \r\n\t", open + 1);
            if (end == block.npos || end - open < 4096 || block.substr(end, 3) != "));") continue;
            const auto list = block.substr(open + 1, end - open - 1);
            const auto [it, first] = lists.emplace(list, id);
            if (!first) {
                const auto comma = list.find(',');
                if (comma == list.npos) continue;
                // Keep a valid singleton list until the model is parsed. Earlier
                // list keys still reference the original block, so defer moves.
                m_aliases.emplace(id, it->second);
                skips.emplace_back(open + 1 + comma, end);
            }
            i = end + 2;
            m_prev = ';';
        }
        size_t written = 0, start = 0;
        for (const auto& [from, to] : skips) {
            std::memmove(data + written, data + start, from - start);
            written += from - start;
            start = to;
        }
        if (start != 0) std::memmove(data + written, data + start, size - start);
        return written + size - start;
    }

    bool restore(STEPCAFControl_Reader& reader, bool& layerGraphPending)
    {
        if (m_aliases.empty()) return true;
        const auto model = reader.Reader().StepModel();
        std::unordered_map<int, Handle(StepVisual_PresentationLayerAssignment)> layers;
        for (int i = 1; i <= model->NbEntities(); ++i) {
            auto layer = Handle(StepVisual_PresentationLayerAssignment)::DownCast(model->Value(i));
            if (layer) layers.emplace(model->IdentLabel(layer), layer);
        }
        for (auto [id, source] : m_aliases) {
            auto layer = layers.find(id), original = layers.find(source);
            if (layer == layers.end() || original == layers.end() || !original->second->AssignedItems())
                return false;
            layer->second->SetAssignedItems(original->second->AssignedItems());
        }
        layerGraphPending = true;
        return true;
    }
private:
    bool m_comment = false, m_string = false;
    char m_prev = 0;
    std::unordered_map<int, int> m_aliases;
};

// Feeds the STEP parser from a file while reporting progress. Returning end-of-file
// once the user aborts is the only way to interrupt OpenCascade's parser.
class ProgressFileBuf : public std::streambuf {
public:
    ProgressFileBuf(const FilePath& filepath, TaskProgress* progress, bool compact = true)
        : m_file(filepath, std::ios::binary), m_progress(progress), m_buffer(1 << 20)
    {
        if (m_file) {
            m_file.seekg(0, std::ios::end);
            m_size = m_file.tellg();
            m_file.seekg(0, std::ios::beg);
            m_compact = compact && m_size >= (512LL << 20);
            if (m_compact) m_buffer.resize(64 << 20);
        }
    }
    bool isOpen() const { return bool(m_file); }
    bool aborted() const { return m_aborted; }
    StepLayerLists layerLists;

protected:
    int_type underflow() override
    {
        if (!m_file || TaskProgress::isAbortRequested(m_progress)) {
            m_aborted = m_aborted || bool(m_file);
            return traits_type::eof();
        }
        m_file.read(m_buffer.data(), std::streamsize(m_buffer.size()));
        auto count = size_t(m_file.gcount());
        if (count == 0)
            return traits_type::eof();
        m_read += count;
        if (m_compact)
            count = layerLists.compact(m_buffer.data(), count);
        if (m_progress && m_size > 0)
            m_progress->setValue(100. * double(m_read) / double(m_size));
        setg(m_buffer.data(), m_buffer.data(), m_buffer.data() + count);
        return traits_type::to_int_type(m_buffer[0]);
    }

private:
    std::ifstream m_file;
    TaskProgress* m_progress = nullptr;
    std::vector<char> m_buffer;
    long long m_size = 0;
    long long m_read = 0;
    bool m_aborted = false;
    bool m_compact = false;
};
#endif

} // namespace

bool cafReadFile(STEPCAFControl_Reader& reader, const FilePath& filepath, TaskProgress* progress,
                 bool& layerGraphPending) {
    layerGraphPending = false;
#if OCC_VERSION_HEX >= 0x070900
    ProgressFileBuf buf(filepath, progress);
    if (!buf.isOpen())
        return false;
    std::istream stream(&buf);
    const IFSelect_ReturnStatus status = reader.ReadStream(filepath.u8string().c_str(), stream);
    if (status != IFSelect_RetDone || buf.aborted() || TaskProgress::isAbortRequested(progress))
        return false;
    if (buf.layerLists.restore(reader, layerGraphPending)) return true;
    // A reader that discarded STEP identifiers cannot resolve the aliases.
    // Never transfer a partially restored model.
    ProgressFileBuf original(filepath, progress, false);
    if (!original.isOpen() || TaskProgress::isAbortRequested(progress)) return false;
    std::istream retry(&original);
    return reader.ReadStream(filepath.u8string().c_str(), retry) == IFSelect_RetDone && !original.aborted();
#else
    if (!cafGenericReadFile(reader, filepath, progress)) return false;
#if OCC_VERSION_HEX >= 0x070500
    recoverNumericMeasures(reader, filepath);
#endif
    return true;
#endif
}

TDF_LabelSequence cafTransfer(IGESCAFControl_Reader& reader, DocumentPtr doc, TaskProgress* progress) {
    return cafGenericReadTransfer(reader, doc, progress);
}

TDF_LabelSequence cafTransfer(STEPCAFControl_Reader& reader, DocumentPtr doc, TaskProgress* progress) {
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 5, 0) && OCC_VERSION_HEX < OCC_VERSION_CHECK(7, 10, 0)
    // OCCT ReadMaterials converts lengths but treats prefixed SI masses as grams.
    // Only adjust mass/length^3 during transfer. A reader can be transferred again.
    std::unordered_map<StepBasic_MeasureWithUnit*, double> original;
    auto restore = gsl::finally([&] {
        for (const auto& [measure, value] : original)
            measure->SetValueComponent(value);
    });
    const auto model = reader.Reader().StepModel();
    if (reader.GetMatMode() && model) {
        for (int i = 1; i <= model->NbEntities(); ++i) {
            const auto item = OccHandle<StepRepr_MeasureRepresentationItem>::DownCast(model->Value(i));
            if (!item || !item->Measure() || !item->Measure()->ValueComponentMember())
                continue;

            const auto measure = item->Measure();
            const auto unit = measure->UnitComponent().DerivedUnit();
            if (!unit || !unit->Elements() || unit->NbElements() != 2)
                continue;

            auto mass = unit->ElementsValue(1);
            auto length = unit->ElementsValue(2);
            if (!mass || !length)
                continue;
            if (mass->Exponent() == -3.)
                std::swap(mass, length);
            if (mass->Exponent() != 1. || length->Exponent() != -3.
                    || !OccHandle<StepBasic_SiUnitAndLengthUnit>::DownCast(length->Unit()))
                continue;

            const auto si = OccHandle<StepBasic_SiUnitAndMassUnit>::DownCast(mass->Unit());
            if (si && si->Name() == StepBasic_sunGram && si->HasPrefix()
                    && original.emplace(measure.get(), measure->ValueComponent()).second) {
                measure->SetValueComponent(
                    measure->ValueComponent() * STEPConstruct_UnitContext::ConvertSiPrefix(si->Prefix())
                );
            }
        }
    }
#endif
    return cafGenericReadTransfer(reader, doc, progress);
}

OccHandle<Transfer_FinderProcess> cafFinderProcess(const IGESCAFControl_Writer& writer) {
    return writer.TransferProcess();
}

OccHandle<Transfer_FinderProcess> cafFinderProcess(const STEPCAFControl_Writer& writer) {
    return writer.Writer().WS()->TransferWriter()->FinderProcess();
}

bool cafTransfer(IGESCAFControl_Writer& writer, gsl::span<const ApplicationItem> appItems, TaskProgress* progress) {
    return cafGenericWriteTransfer(writer, appItems, progress);
}

bool cafTransfer(STEPCAFControl_Writer& writer, gsl::span<const ApplicationItem> appItems, TaskProgress* progress) {
    return cafGenericWriteTransfer(writer, appItems, progress);
}

} // namespace Vexo::IO::Private
