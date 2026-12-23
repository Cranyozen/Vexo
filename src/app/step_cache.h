#pragma once

#include "../base/application.h"
#include "../base/task_progress.h"
#include "../io_occ/io_occ_step.h"
#include "../qtcommon/filepath_conv.h"
#include "app_module.h"
#include "app_module_properties.h"
#include <QCryptographicHash>
#include <QDataStream>
#include <QDateTime>
#include <QFileInfo>
#include <QDir>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QRegularExpression>
#include <BinXCAFDrivers_DocumentRetrievalDriver.hxx>
#include <BinXCAFDrivers_DocumentStorageDriver.hxx>
#include <Message.hxx>
#include <XCAFDoc_DocumentTool.hxx>

namespace Vexo {

// Used only for opening a new, single-root STEP document. Never merge cached
// data into an existing document. Cache before compound expansion.
class StepCache {
public:
    StepCache(const FilePath& fp, AppModule* module, TaskProgress* progress = nullptr)
    {
#if OCC_VERSION_HEX >= 0x070900
        QFile input(filepathTo<QString>(fp));
        if (input.size() < 128 * 1024 * 1024 || qEnvironmentVariableIsSet("VEXO_DISABLE_STEP_CACHE")
                || module->ioSystem()->probeFormat(fp) != IO::Format_STEP
                || !input.open(QIODevice::ReadOnly))
            return;
        const auto& props = *module->properties();
        if (props.meshingQuality.value() == AppModuleProperties::BRepMeshQuality::UserDefined)
            return;
        m_source = input.fileName();
        m_modified = QFileInfo(input).lastModified();
        m_size = input.size();
        IO::OccStepReader reader;
        reader.applyProperties(module->findReaderParameters(IO::Format_STEP));
        const auto& p = reader.constParameters();
        QCryptographicHash hash(QCryptographicHash::Sha256);
        QByteArray key;
        QDataStream stream(&key, QIODevice::WriteOnly);
        stream << 1 << int(OCC_VERSION_HEX) << int(props.meshingQuality.value())
               << int(p.productContext) << int(p.assemblyLevel) << int(p.preferredShapeRepresentation)
               << p.readShapeAspect << p.readSubShapesNames << int(p.encoding);
        hash.addData(key);
        if (qEnvironmentVariableIsSet("VEXO_FAST_STEP"))
            hash.addData("no-colors-layers", 16);
        {
            TaskProgress hashProgress(progress, 5, Command::textIdTr("Checking cache"));
            QByteArray chunk(4 << 20, Qt::Uninitialized);
            qint64 done = 0;
            for (qint64 n; (n = input.read(chunk.data(), chunk.size())) > 0; ) {
                if (TaskProgress::isAbortRequested(progress)) return;
                hash.addData(chunk.constData(), int(n));
                done += n;
                hashProgress.setValue(100. * double(done) / double(m_size));
            }
        }
        if (!sourceUnchanged())
            return;
        const auto root = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        if (root.isEmpty()) return;
        QDir dir(root + "/step-v1");
        if (!dir.mkpath(".")) return;
        m_path = dir.filePath(QString::fromLatin1(hash.result().toHex()) + ".xbf");
#endif
    }

    bool restore(const DocumentPtr& doc, const ApplicationPtr& app)
    {
        if (m_path.isEmpty() || !QFile::exists(m_path)) return false;
        const auto empty = doc->GetData();
        bool valid = false;
        try {
            Handle(BinXCAFDrivers_DocumentRetrievalDriver) reader = new BinXCAFDrivers_DocumentRetrievalDriver;
            reader->SetFormat(Document::NameFormatBinary);
            reader->Read(TCollection_ExtendedString(m_path.toUtf8().constData(), true), doc, app);
            if (reader->GetStatus() == PCDM_RS_OK && XCAFDoc_DocumentTool::IsXCAFDocument(doc)) {
                TDF_LabelSequence roots;
                XCAFDoc_DocumentTool::ShapeTool(doc->Main())->GetFreeShapes(roots);
                valid = roots.Size() == 1 && !XCaf::shape(roots.First()).IsNull();
            }
        }
        catch (const Standard_Failure&) {}
        if (!valid || !sourceUnchanged()) {
            if (doc->GetData() != empty)
                doc->SetData(empty);
            doc->initXCaf();
            return false;
        }
        doc->initXCaf();
        doc->addEntityTreeNodeSequence(doc->xcaf().topLevelFreeShapes());
        return true;
    }

    void save(const DocumentPtr& doc)
    {
#if OCC_VERSION_HEX >= 0x070900
        if (m_path.isEmpty() || !sourceUnchanged() || doc->xcaf().topLevelFreeShapes().Size() != 1) return;
        QTemporaryFile file(m_path + ".XXXXXX");
        if (!file.open()) return;
        file.close();
        try {
            Handle(BinXCAFDrivers_DocumentStorageDriver) writer = new BinXCAFDrivers_DocumentStorageDriver;
            writer->SetFormat(Document::NameFormatBinary);
            writer->SetWithTriangles(Message::DefaultMessenger(), true);
            writer->Write(doc, TCollection_ExtendedString(file.fileName().toUtf8().constData(), true));
            if (writer->IsError() || !file.size() || !sourceUnchanged() || !file.rename(m_path)) return;
            file.setAutoRemove(false);
            QDir dir = QFileInfo(m_path).dir();
            const auto entries = dir.entryInfoList({"*.xbf"}, QDir::Files | QDir::NoSymLinks, QDir::Time);
            const QRegularExpression cacheName("^[0-9a-f]{64}\\.xbf$");
            qint64 total = 0;
            for (const auto& entry : entries) {
                if (!cacheName.match(entry.fileName()).hasMatch()) continue;
                total += entry.size();
                if (total > 4096LL * 1024 * 1024)
                    QFile::remove(entry.absoluteFilePath());
            }
        }
        catch (const Standard_Failure&) {} // Cache writes are optional.
#endif
    }
private:
    bool sourceUnchanged() const {
        const QFileInfo current(m_source);
        return current.size() == m_size && current.lastModified() == m_modified;
    }
    QString m_source;
    QDateTime m_modified;
    qint64 m_size = 0;
    QString m_path;
};
}
