/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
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
#include <StepBasic_SiUnitAndMassUnit.hxx>
#include <StepBasic_SiUnitAndLengthUnit.hxx>
#include <StepRepr_MeasureRepresentationItem.hxx>
#include <fstream>
#include <istream>
#include <unordered_map>
#include <vector>
#include <gsl/util>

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

// Feeds the STEP parser from a file while reporting progress. Returning end-of-file
// once the user aborts is the only way to interrupt OpenCascade's parser.
class ProgressFileBuf : public std::streambuf {
public:
    ProgressFileBuf(const FilePath& filepath, TaskProgress* progress)
        : m_file(filepath, std::ios::binary), m_progress(progress), m_buffer(1 << 20)
    {
        if (m_file) {
            m_file.seekg(0, std::ios::end);
            m_size = m_file.tellg();
            m_file.seekg(0, std::ios::beg);
        }
    }
    bool isOpen() const { return bool(m_file); }
    bool aborted() const { return m_aborted; }

protected:
    int_type underflow() override
    {
        if (!m_file || TaskProgress::isAbortRequested(m_progress)) {
            m_aborted = m_aborted || bool(m_file);
            return traits_type::eof();
        }
        m_file.read(m_buffer.data(), std::streamsize(m_buffer.size()));
        const auto count = size_t(m_file.gcount());
        if (count == 0)
            return traits_type::eof();
        m_read += count;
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
};

} // namespace

bool cafReadFile(STEPCAFControl_Reader& reader, const FilePath& filepath, TaskProgress* progress) {
#if OCC_VERSION_HEX >= 0x070900
    ProgressFileBuf buf(filepath, progress);
    if (!buf.isOpen())
        return false;
    std::istream stream(&buf);
    const IFSelect_ReturnStatus status = reader.ReadStream(filepath.u8string().c_str(), stream);
    return status == IFSelect_RetDone && !buf.aborted();
#else
    return cafGenericReadFile(reader, filepath, progress);
#endif
}

TDF_LabelSequence cafTransfer(IGESCAFControl_Reader& reader, DocumentPtr doc, TaskProgress* progress) {
    return cafGenericReadTransfer(reader, doc, progress);
}

TDF_LabelSequence cafTransfer(STEPCAFControl_Reader& reader, DocumentPtr doc, TaskProgress* progress) {
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 9, 0) && OCC_VERSION_HEX < OCC_VERSION_CHECK(7, 10, 0)
    // OCCT 7.9 ReadMaterials converts lengths but treats prefixed SI masses as grams.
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
