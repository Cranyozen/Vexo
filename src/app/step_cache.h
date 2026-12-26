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
#if OCC_VERSION_HEX >= 0x070900
#include <PCDM_ReadWriter.hxx>
#include <Standard_ArrayStreamBuffer.hxx>
#include <Storage_Data.hxx>
#endif
#include <XCAFDoc_DocumentTool.hxx>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <bcrypt.h>
#endif

namespace Vexo {

#ifdef Q_OS_WIN
// Use the system SHA-256 provider for multi-GB files. Snapshot the running
// digest so the expanded key can append its suffix without a second file pass.
class StepCacheHash {
public:
    StepCacheHash() {
        if (BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0)
            valid = BCryptCreateHash(provider, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
    }
    StepCacheHash(const StepCacheHash&) = delete;
    StepCacheHash& operator=(const StepCacheHash&) = delete;
    ~StepCacheHash() {
        if (hash) BCryptDestroyHash(hash);
        if (provider) BCryptCloseAlgorithmProvider(provider, 0);
    }
    void addData(const char* bytes, int count) {
        valid = valid && BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<char*>(bytes)), count, 0) >= 0;
    }
    QByteArray result() const {
        BCRYPT_HASH_HANDLE copy = nullptr;
        if (!valid || BCryptDuplicateHash(hash, &copy, nullptr, 0, 0) < 0) return {};
        QByteArray digest(32, Qt::Uninitialized);
        const auto status = BCryptFinishHash(copy, reinterpret_cast<PUCHAR>(digest.data()), digest.size(), 0);
        BCryptDestroyHash(copy);
        return status >= 0 ? digest : QByteArray{};
    }
private:
    BCRYPT_ALG_HANDLE provider = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool valid = false;
};
#endif

// Used only for opening a new, single-root STEP document. Never merge cached
// data into an existing document. Expanded documents have a separate key.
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
#ifdef Q_OS_WIN
        StepCacheHash hash;
#else
        QCryptographicHash hash(QCryptographicHash::Sha256);
#endif
        QByteArray key;
        QDataStream stream(&key, QIODevice::WriteOnly);
        stream << 1 << int(OCC_VERSION_HEX) << int(props.meshingQuality.value())
               << int(p.productContext) << int(p.assemblyLevel) << int(p.preferredShapeRepresentation)
               << p.readShapeAspect << p.readSubShapesNames << int(p.encoding);
        hash.addData(key.constData(), key.size());
        if (qEnvironmentVariableIsSet("VEXO_FAST_STEP"))
            hash.addData("no-colors-layers", 16);
        else if (qEnvironmentVariableIsSet("VEXO_STEP_NO_LAYERS"))
            hash.addData("no-layers", 9);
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
            if (done != m_size) return;
        }
        if (!sourceUnchanged())
            return;
        const auto root = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        if (root.isEmpty()) return;
        QDir dir(root + "/step-v1");
        if (!dir.mkpath(".")) return;
        const auto digest = hash.result();
        if (digest.isEmpty()) return;
        m_path = dir.filePath(QString::fromLatin1(digest.toHex()) + ".xbf");
        if (module->application()->autoExpandCompoundToAssembly()) {
            m_unexpandedPath = m_path;
            hash.addData("expanded-v1", 11);
            const auto expanded = hash.result();
            if (expanded.isEmpty()) {
                m_path.clear();
                return;
            }
            m_path = dir.filePath(QString::fromLatin1(expanded.toHex()) + ".xbf");
        }
#endif
    }

    bool restore(const DocumentPtr& doc, const ApplicationPtr& app)
    {
        if (m_path.isEmpty()) return false;
        const bool migrate = !QFile::exists(m_path);
        if (migrate && (m_unexpandedPath.isEmpty() || !QFile::exists(m_unexpandedPath)))
            return false;
        const auto empty = doc->GetData();
        bool valid = false;
        try {
            Handle(BinXCAFDrivers_DocumentRetrievalDriver) reader = new BinXCAFDrivers_DocumentRetrievalDriver;
            reader->SetFormat(Document::NameFormatBinary);
            const auto& path = migrate ? m_unexpandedPath : m_path;
#if OCC_VERSION_HEX >= 0x070900
            // Avoid thousands of small stream reads and seeks. Limit mapped working
            // set for very large caches and keep the native file reader as fallback.
            QFile file(path);
            const auto size = file.size();
            auto bytes = size > 0 && size <= (512LL << 20) && file.open(QIODevice::ReadOnly)
                    ? file.map(0, size) : nullptr;
            if (bytes) {
                Standard_ArrayStreamBuffer buffer(reinterpret_cast<const char*>(bytes), size);
                std::istream input(&buffer);
                Handle(Storage_Data) data;
                if (PCDM_ReadWriter::FileFormat(input, data).IsEmpty() || !data)
                    return false;
                reader->Read(input, data, doc, app);
            }
            else
#endif
                reader->Read(TCollection_ExtendedString(path.toUtf8().constData(), true), doc, app);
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
        const auto roots = doc->xcaf().topLevelFreeShapes();
        if (migrate) {
            doc->addEntityTreeNodeSequence(roots, [&] { save(doc); });
        }
        else {
            // Expand() mutates labels. Replaying it can also expand nested compounds
            // one level further than on the original import.
            doc->publishCachedRoot(roots.First());
        }
        return true;
    }

    void save(const DocumentPtr& doc)
    {
#if OCC_VERSION_HEX >= 0x070900
        if (m_path.isEmpty() || !sourceUnchanged() || doc->xcaf().topLevelFreeShapes().Size() != 1
                || doc->m_app->autoExpandCompoundToAssembly() != !m_unexpandedPath.isEmpty())
            return;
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
    QString m_unexpandedPath;
};
}
