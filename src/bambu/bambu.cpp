#include "bambu.h"
#include "zpac.h"
#include "zip_headers.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <QHash>
#include <QSet>
#include <cmath>
#include <limits>

namespace Vexo::IO {
namespace {
QString transform(QString text)
{
    // Assimp parses matrix entries with stof, which rejects subnormal values.
    auto fields = text.simplified().split(' ');
    for (auto& token : fields) {
        bool valid = false;
        double v = token.toDouble(&valid);
        if (valid && std::abs(v) < std::numeric_limits<float>::min())
            token = "0";
    }
    return fields.join(' ');
}

struct Package {
    QHash<QString,int> numbers;
    QSet<QString> objects;
    QSet<QString> references;
    QStringList parts;
    QByteArray resources, build;
    QString unit = "millimeter";
    int id(const QString& path, const QString& number, bool definition) {
        const QString key = path + "#" + number;
        if (!numbers.contains(key)) numbers.insert(key,numbers.size()+1);
        if (definition) objects.insert(key);
        else references.insert(key);
        return numbers.value(key);
    }

    bool parse(const QString& path, const QByteArray& bytes, bool root) {
        QXmlStreamReader xml(bytes);
        // Standalone model XML may omit the production prefix declaration.
        xml.addExtraNamespaceDeclaration(QXmlStreamNamespaceDeclaration(
                QStringLiteral("p"), QStringLiteral("http://schemas.microsoft.com/3dmanufacturing/production/2015/06")));
        QByteArray local;
        QXmlStreamWriter res(&local), items(&build);
        QXmlStreamWriter* writer = nullptr;
        int depth = 0;
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isDTD() || xml.isEntityReference()) return false;
            if (xml.isEndElement() && writer) {
                writer->writeEndElement();
                if (--depth == 0) writer = nullptr;
                continue;
            }
            if (!xml.isStartElement()) continue;
            const auto name = xml.name().toString();
            const auto attrs = xml.attributes();
            if (root && name == "model" && attrs.hasAttribute("unit"))
                unit = attrs.value("unit").toString();
            if (!writer) {
                if (name == "object") writer = &res;
                else if (root && name == "item") writer = &items;
                else continue;
            }
            if (++depth > 64) return false;
            writer->writeStartElement(name);
            if (name == "object") {
                const auto number = attrs.value("id").toString();
                if (number.isEmpty() || objects.contains(path+"#"+number)) return false;
                writer->writeAttribute("id",QString::number(id(path,number,true)));
                writer->writeAttribute("type","model");
                if (attrs.hasAttribute("name")) writer->writeAttribute("name",attrs.value("name").toString());
            } else if (name == "component" || name == "item") {
                QString target = path;
                for (const auto& attr : attrs) {
                    if (attr.name().toString() != "path") continue;
                    QString ref = attr.value().toString();
                    if (!ref.startsWith('/')) ref = path.left(path.lastIndexOf('/')+1)+ref;
                    target = QDir::cleanPath(ref);
                    if (target.startsWith('/')) target.remove(0,1);
                    if (!target.startsWith("3D/") || !target.endsWith(".model")) return false;
                    if (!parts.contains(target)) parts.append(target);
                }
                const auto number = attrs.value("objectid").toString();
                writer->writeAttribute("objectid",QString::number(id(target,number,false)));
                if (attrs.hasAttribute("transform"))
                    writer->writeAttribute("transform",transform(attrs.value("transform").toString()));
            } else if (name == "vertex" || name == "triangle") {
                for (const auto& a : attrs) {
                    const auto k = a.name().toString();
                    if (k=="x" || k=="y" || k=="z" || k=="v1" || k=="v2" || k=="v3")
                        writer->writeAttribute(k,a.value().toString());
                }
            }
        }
        resources.append(local);
        return !xml.hasError() && depth==0;
    }
};
}

bool withModelArchive(const std::string& path, const std::function<void(const std::string&)>& read,
                      std::string& error)
{
    const auto source = QString::fromUtf8(path.c_str());
    if (source.endsWith(".zpac", Qt::CaseInsensitive))
        return withZpac(source, read, error);
    if (!source.endsWith(".3mf",Qt::CaseInsensitive)) { read(path); return true; }
    QZipReader zip(source);
    const QString main = "3D/3dmodel.model";
    QHash<QString,qint64> sizes;
    for (const auto& file : zip.fileInfoList()) sizes.insert(file.filePath,file.size);
    qint64 budget = 512LL*1024*1024;
    auto load = [&](const QString& part) -> QByteArray {
        const auto size = sizes.value(part,-1);
        if (size <= 0 || size > budget) return {};
        budget -= size;
        return zip.fileData(part);
    };
    auto root = load(main);
    // Some regression tools save the standalone 3MF model XML under a .3mf suffix.
    if (root.isEmpty() && sizes.isEmpty()) {
        QFile xml(source);
        if (xml.open(QIODevice::ReadOnly) && xml.size() <= budget && xml.peek(64).trimmed().startsWith('<')) {
            QXmlStreamReader reader(&xml);
            if (reader.readNextStartElement() && reader.name().toString() == "model"
                    && reader.namespaceUri().toString() == "http://schemas.microsoft.com/3dmanufacturing/core/2015/02"
                    && xml.seek(0))
                root = xml.read(budget);
        }
    }
    if (root.isEmpty() || (!sizes.isEmpty() && !root.contains("BambuStudio") && !root.contains("3D/Objects/"))) {
        read(path); return true;
    }
    Package pkg;
    pkg.parts.append(main);
    error = "Invalid or oversized 3MF geometry";
    if (!pkg.parse(main,root,true)) return false;
    for (int i=1;i<pkg.parts.size();++i) {
        const QString part = pkg.parts[i];
        if (!pkg.parse(part,load(part),false)) return false;
    }
    if (pkg.build.isEmpty() || !pkg.resources.contains("<triangle ") ||
        !pkg.references.subtract(pkg.objects).isEmpty()) {
        error = "Missing 3MF component or mesh"; return false;
    }
    QTemporaryDir dir;
    error = "Cannot create temporary 3MF geometry";
    if (!dir.isValid()) return false;
    const QString file = dir.filePath("model.3mf");
    QZipWriter out(file);
    out.setCompressionPolicy(QZipWriter::NeverCompress);
    out.addFile("[Content_Types].xml",QByteArrayLiteral(R"(<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/></Types>)"));
    out.addFile("_rels/.rels",QByteArrayLiteral(R"(<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rel0" Target="/3D/3dmodel.model" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>)"));
    QByteArray model;
    QXmlStreamWriter header(&model);
    header.writeStartElement("model");
    header.writeDefaultNamespace("http://schemas.microsoft.com/3dmanufacturing/core/2015/02");
    header.writeAttribute("unit",pkg.unit);
    header.writeStartElement("resources");
    header.writeCharacters("");
    model += pkg.resources;
    model += "</resources><build>";
    model += pkg.build;
    model += "</build></model>";
    out.addFile(main,model);
    out.close();
    if (out.status()!=QZipWriter::NoError) return false;

    read(file.toUtf8().toStdString());
    error.clear();
    return true;
}
}
