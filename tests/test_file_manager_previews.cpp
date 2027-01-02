// SPDX-License-Identifier: BSD-2-Clause
#include "test_app.h"

#if defined(VEXO_EXPLORER) || defined(Q_OS_LINUX)
#ifdef VEXO_EXPLORER
#include <qt_windows.h>
#include "../src/shell/windows_cache.h"
#include "../src/shell/windows_registration.h"
#include <thumbcache.h>
#include <wrl/client.h>
#include <QLibrary>
#include <QWidget>
#else
#include "../src/shell/freedesktop_thumbnails.h"
#endif
#include "../src/app/recent_files.h"
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QUuid>

namespace Vexo {

void TestApp::fileManagerPreviews()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    QFile model(temp.filePath(QStringLiteral("轮轴 #1.step")));
    QVERIFY(model.open(QIODevice::WriteOnly));
    const auto data = QUuid::createUuid().toByteArray() + QByteArray(32768, 'a');
    QCOMPARE(model.write(data), data.size());
    model.close();

    QImage original(Thumbnail::renderSize(), QImage::Format_ARGB32);
    original.fill(Qt::transparent);
    QPainter painter(&original);
    painter.fillRect(200, 100, 400, 300, QColor(255, 0, 0, 128));
    painter.end();
    Thumbnail thumbnail;
    QVERIFY(thumbnail.setImage(original));

#ifdef VEXO_EXPLORER
    using Microsoft::WRL::ComPtr;
    struct Apartment {
        HRESULT status = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        ~Apartment() { if (SUCCEEDED(status)) CoUninitialize(); }
    } apartment;
    QVERIFY(SUCCEEDED(apartment.status));
    // Load the real DLL without changing any file associations or COM registrations.
    QLibrary dll(QCoreApplication::applicationDirPath() + "/vexo-preview.dll");
    const auto getClass = reinterpret_cast<decltype(&DllGetClassObject)>(dll.resolve("DllGetClassObject"));
    QVERIFY2(getClass, qPrintable(dll.errorString()));
    auto create = [&](const Explorer::Handler& handler, REFIID iid, void** result) {
        CLSID clsid{};
        ComPtr<IClassFactory> factory;
        return SUCCEEDED(CLSIDFromString(handler.id, &clsid))
                && SUCCEEDED(getClass(clsid, IID_PPV_ARGS(&factory)))
                && SUCCEEDED(factory->CreateInstance(nullptr, iid, result));
    };
    const auto path = QDir::toNativeSeparators(model.fileName()).toStdWString();
    ComPtr<IStream> stream;
    QVERIFY(SUCCEEDED(SHCreateStreamOnFileEx(path.c_str(), STGM_READ | STGM_SHARE_DENY_NONE,
                                             FILE_ATTRIBUTE_NORMAL, FALSE, nullptr, &stream)));
    const auto dir = Explorer::cacheDirectory();
    const auto target = Explorer::cachePath(stream.Get(), dir, false);
    QVERIFY(!target.empty());
    QVERIFY(QDir().mkpath(QString::fromStdWString(dir)));
    QFile cached(QString::fromStdWString(target));
    QVERIFY(!cached.exists());
    ComPtr<IInitializeWithStream> init;
    QVERIFY(create(Explorer::thumbnail, IID_PPV_ARGS(&init)));
    QVERIFY(SUCCEEDED(init->Initialize(stream.Get(), STGM_READ)));
    QVERIFY(FAILED(init->Initialize(stream.Get(), STGM_READ)));
    ComPtr<IThumbnailProvider> provider;
    QVERIFY(SUCCEEDED(init.As(&provider)));
    HBITMAP bitmap = nullptr;
    WTS_ALPHATYPE alpha;
    QVERIFY(FAILED(provider->GetThumbnail(256, &bitmap, &alpha)));
    QVERIFY(!bitmap);

    QVERIFY(cached.open(QIODevice::WriteOnly | QIODevice::NewOnly));
    struct Cleanup {
        QFile& file;
        ~Cleanup() { file.remove(); }
    } cleanup{cached};
    QCOMPARE(cached.write(thumbnail.imageData), thumbnail.imageData.size());
    cached.close();
    for (const auto edge : {1u, 256u, 1024u}) {
        QVERIFY(SUCCEEDED(provider->GetThumbnail(edge, &bitmap, &alpha)));
        BITMAP info{};
        QVERIFY(GetObjectW(bitmap, sizeof(info), &info));
        QCOMPARE(alpha, WTSAT_ARGB);
        QCOMPARE(info.bmWidth, LONG(std::min(edge, 912u)));
        QCOMPARE(info.bmHeight, edge == 1 ? 1L : edge == 256 ? 162L : 576L);
        if (edge > 1) {
            const auto pixels = static_cast<const DWORD*>(info.bmBits);
            QCOMPARE(pixels[0], DWORD(0));
            QCOMPARE(pixels[info.bmWidth * (info.bmHeight / 2) + info.bmWidth / 2], DWORD(0x80800000));
        }
        DeleteObject(bitmap);
        bitmap = nullptr;
    }

    ComPtr<IInitializeWithStream> paneInit;
    QVERIFY(create(Explorer::preview, IID_PPV_ARGS(&paneInit)));
    QVERIFY(SUCCEEDED(paneInit->Initialize(stream.Get(), STGM_READ)));
    ComPtr<IPreviewHandler> pane;
    QVERIFY(SUCCEEDED(paneInit.As(&pane)));
    QWidget host;
    RECT rect{0, 0, 320, 240};
    auto hwnd = reinterpret_cast<HWND>(host.winId());
    QVERIFY(SUCCEEDED(pane->SetWindow(hwnd, &rect)));
    QVERIFY(SUCCEEDED(pane->DoPreview()));
    rect.right = 400;
    QVERIFY(SUCCEEDED(pane->SetRect(&rect)));
    HWND child = GetWindow(hwnd, GW_CHILD);
    QVERIFY(child);
    RECT actual{};
    QVERIFY(GetClientRect(child, &actual));
    QCOMPARE(actual.right, 400L);
    QVERIFY(SUCCEEDED(pane->Unload()));
    QVERIFY(!IsWindow(child));

    QVERIFY(cached.open(QIODevice::WriteOnly | QIODevice::Truncate));
    cached.write("bad PNG");
    cached.close();
    QVERIFY(FAILED(provider->GetThumbnail(256, &bitmap, &alpha)));
    QVERIFY(!bitmap);
    QVERIFY(model.open(QIODevice::Append));
    model.write("changed");
    model.close();
    QVERIFY(Explorer::cachePath(stream.Get(), dir, true).empty());
#else
    const auto root = temp.filePath("cache");
    const QFileInfo source(model);
    QVERIFY(publishDesktopThumbnails(root, source, thumbnail.imageData));
    const auto uri = QUrl::fromLocalFile(model.fileName()).toEncoded();
    const auto name = QCryptographicHash::hash(uri, QCryptographicHash::Md5).toHex() + ".png";
    int edge = 128;
    for (const auto& size : {"normal", "large", "x-large", "xx-large"}) {
        const auto path = root + "/thumbnails/" + size + '/' + QString::fromLatin1(name);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        // GIO checks uncompressed PNG text chunks only, including long URIs.
        QVERIFY(file.readAll().contains(QByteArrayLiteral("tEXtThumb::URI\0") + uri));
        const QImage image(path);
        QVERIFY(!image.isNull() && image.hasAlphaChannel());
        QCOMPARE(image.width(), qMin(edge, original.width()));
        edge *= 2;
        QCOMPARE(image.text("Thumb::URI"), QString::fromLatin1(uri));
        QCOMPARE(image.text("Thumb::MTime"), QString::number(source.lastModified().toSecsSinceEpoch()));
        QCOMPARE(image.text("Thumb::Size"), QString::number(source.size()));
        QVERIFY(!QFileInfo(path).permission(QFile::ReadGroup));
        QVERIFY(!QFileInfo(path).permission(QFile::ReadOther));
    }
    // An up-to-date shared entry needs no new decode or write.
    QVERIFY(publishDesktopThumbnails(root, source, {}));
    QVERIFY(model.open(QIODevice::Append));
    model.write("changed");
    model.close();
    QVERIFY(!publishDesktopThumbnails(root, QFileInfo(model), {}));
#endif
}

} // namespace Vexo
#endif
