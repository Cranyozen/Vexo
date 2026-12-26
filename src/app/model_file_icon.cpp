#include "model_file_icon.h"
#include <QBuffer>
#include <QDataStream>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>

namespace Vexo {
namespace {
QColor accent(const QString& suffix)
{
    static const struct { const char* suffixes; QRgb rgb; } groups[] = {
        {"step stp", 0x175ce0}, {"igs iges", 0x007da2}, {"dxf", 0xc72839},
        {"brep occ rle", 0x00786a}, {"stl", 0xd34a09}, {"amf", 0x995628},
        {"3mf", 0xbd3166}, {"obj", 0x7139cc}, {"off", 0x536583},
        {"ply", 0x517c13}, {"glb gltf", 0x008052}, {"fbx", 0xb92584},
        {"dae zae", 0x9a39b6}, {"3ds", 0x3752ae}, {"x", 0x357a42},
        {"blend blender blend1 blend2", 0xb66800}, {"wrl wrz vrml", 0x216e92},
        {"x3d x3dv x3db x3dz x3dbz x3dvz", 0x5540bc},
        {"zpac", 0x007e83}
    };
    for (const auto& group : groups) {
        if (QString::fromLatin1(group.suffixes).split(' ').contains(suffix, Qt::CaseInsensitive))
            return QColor::fromRgb(group.rgb);
    }
    return QColor("#5066af");
}

// Fit the actual glyph outlines so font metrics and DPI never shrink the badge.
void drawLabel(QPainter& p, const QString& label, const QRectF& box)
{
    QFont font("Segoe UI");
    font.setBold(true);
    font.setPixelSize(100);
    QPainterPath path;
    path.addText(0, 0, font, label);
    const auto bounds = path.boundingRect();
    if (bounds.isEmpty())
        return;
    const double sy = box.height() / bounds.height();
    const double sx = qMin(sy, box.width() / bounds.width());
    p.save();
    p.translate(box.center());
    p.scale(sx, qMin(sy, 1.9 * sx));
    p.translate(-bounds.center());
    p.fillPath(path, Qt::white);
    p.restore();
}

QString compactLabel(const QString& label)
{
    if (label.startsWith("BLEND"))
        return "BLD";
    if (label.startsWith("X3D"))
        return "X3D";
    if (label == "STEP") return "STP";
    if (label == "IGES") return "IGS";
    if (label == "VRML") return "WRL";
    return label;
}
}

QImage modelFileIcon(const QString& suffix, int size)
{
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    p.setPen(Qt::NoPen);
    const auto color = accent(suffix);
    const auto label = compactLabel(suffix.toUpper());
    const bool small = size <= 32;
    p.scale(size / 100., size / 100.);
    QLinearGradient paper(14, 0, 80, 98);
    paper.setColorAt(0, small ? QColor("#ffffff") : color.lighter(140));
    paper.setColorAt(1, small ? QColor("#cfdae8") : color.darker(135));
    QPainterPath sheet;
    sheet.moveTo(21, 2);
    sheet.lineTo(63, 2);
    sheet.lineTo(88, 27);
    sheet.lineTo(88, 88);
    sheet.quadTo(88, 98, 78, 98);
    sheet.lineTo(21, 98);
    sheet.quadTo(11, 98, 11, 88);
    sheet.lineTo(11, 12);
    sheet.quadTo(11, 2, 21, 2);
    p.fillPath(sheet, paper);
    QPainterPath fold;
    fold.moveTo(63, 2);
    fold.lineTo(63, 20);
    fold.quadTo(63, 27, 70, 27);
    fold.lineTo(88, 27);
    if (small) {
        p.strokePath(sheet, QPen(QColor("#99aabe"), 3.5));
        p.fillPath(fold, QColor("#a6b5c9"));
    }
    else {
        p.fillPath(fold, QColor(255,255,255,165));
    }

    p.save();
    p.translate(small ? 7 : 4.7, small ? -5 : 1);
    const double cubeScale = small ? 0.8 : 0.9;
    p.scale(cubeScale, cubeScale);
    auto face = [&](QPolygonF points, int alpha) {
        p.setBrush(small ? color.lighter(75 + alpha / 4) : QColor(255,255,255,alpha));
        p.drawPolygon(points);
    };
    face(QPolygonF() << QPointF(47,14) << QPointF(68,25) << QPointF(47,36) << QPointF(26,25), 255);
    face(QPolygonF() << QPointF(26,29) << QPointF(45,39) << QPointF(45,61) << QPointF(26,50), 195);
    face(QPolygonF() << QPointF(49,39) << QPointF(68,29) << QPointF(68,50) << QPointF(49,61), 122);
    p.restore();

    if (small) {
        const int top = qRound(size * .45);
        p.resetTransform();
        p.setBrush(color);
        p.drawRoundedRect(QRectF(0, top, size, size - top), size * .085, size * .085);
        const double inset = size * .12;
        const double height = size * .34;
        drawLabel(p, label, QRectF(inset, (top + size - height) / 2, size - 2 * inset, height));
        return image;
    }
    p.setBrush(color.darker(155));
    p.drawRoundedRect(QRectF(1,58,98,40), 6, 6);
    drawLabel(p, label, QRectF(5,66,90,24));
    return image;
}

// PNG-compressed ICO entries keep Explorer sharp at fractional display scales.
bool saveModelFileIcon(const QString& suffix, const QString& path)
{
    const QList<int> sizes = {16, 20, 24, 28, 32, 40, 48, 64, 96, 128, 256};
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    out << quint16(0) << quint16(1) << quint16(sizes.size());
    quint32 offset = 6 + 16 * sizes.size();
    QByteArray payload;
    for (int size : sizes) {
        QBuffer png;
        png.open(QIODevice::WriteOnly);
        if (!modelFileIcon(suffix, size).save(&png, "PNG"))
            return false;
        out << quint8(size) << quint8(size) << quint16(0) << quint16(1) << quint16(32)
            << quint32(png.size()) << offset;
        payload.append(png.data());
        offset += png.size();
    }
    return out.status() == QDataStream::Ok && file.write(payload) == payload.size() && file.commit();
}
}
