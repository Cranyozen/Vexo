#include "file_associations.h"
#include "file_manager_previews.h"
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <shlobj.h>
#endif
#include "app_module.h"
#include "../base/io_system.h"

#include <QApplication>
#include <QCheckBox>
#include "model_file_icon.h"
#include "theme.h"
#include <QHeaderView>
#include <QDesktopServices>
#include <QUrl>
#include <QLineEdit>
#include <QTableWidget>
#include <QStandardPaths>
#include <QSignalBlocker>
#include <QDir>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#include <QSettings>
#elif defined(Q_OS_LINUX)
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QProcess>
#include <QSaveFile>
#elif defined(Q_OS_MACOS)
#include <CoreServices/CoreServices.h>
#endif

namespace Vexo {
namespace {
QString localized(const char* zh, const char* en, const char* fr)
{
    const auto lang = AppModule::get()->languageCode();
    return QString::fromUtf8(lang == "zh" ? zh : lang == "fr" ? fr : en);
}


enum Role { TypeKey = Qt::UserRole, SearchText };
QString description(IO::Format format)
{
    using namespace IO;
    switch (format) {
    case Format_STEP: return localized("精密实体与装配交换", "CAD solids and assemblies", "Solides et assemblages CAO");
    case Format_IGES: return localized("工程曲线与曲面", "CAD curves and surfaces", "Courbes et surfaces CAO");
    case Format_DXF: return localized("工程图与几何轮廓", "Drawings and outlines", "Dessins et contours");
    case Format_OCCBREP: return localized("OpenCascade 边界表示", "OpenCascade boundary model", "Modèle BRep OpenCascade");
    case Format_STL: return localized("三角网格与 3D 打印", "Triangle mesh for printing", "Maillage pour impression");
    case Format_OBJ: return localized("多边形网格与材质引用", "Mesh and material references", "Maillage et matériaux");
    case Format_PLY: return localized("点云与多边形网格", "Point clouds and meshes", "Nuages de points et maillages");
    case Format_OFF: return localized("顶点与多边形面片", "Vertices and faces", "Sommets et faces");
    case Format_GLTF: return localized("实时渲染与网络场景", "Real-time 3D scenes", "Scènes 3D en temps réel");
    case Format_Blender: return localized("Blender 工程与备份", "Blender project or backup", "Projet ou copie Blender");
    case Format_ZPAC: return localized("CLO / Marvelous Designer 三维服装", "CLO / Marvelous Designer garments", "Vêtements CLO / Marvelous Designer");
    case Format_3MF: case Format_AMF:
        return localized("增材制造与打印模型", "Additive manufacturing", "Fabrication additive");
    case Format_VRML: case Format_X3D:
        return localized("交互式三维场景", "Interactive 3D scenes", "Scènes 3D interactives");
    default: return localized("三维场景与模型交换", "3D scene exchange", "Échange de scènes 3D");
    }
}

#ifdef Q_OS_WIN
const QString classesRoot = "HKEY_CURRENT_USER\\Software\\Classes";
const QString legacy = "Vexo.Model";
QString progId(const QString& ext) { return legacy + ext; }
QString handlers(const QString& ext) { return ext + "/OpenWithProgids/"; }
QString openCommand()
{
    return QStringLiteral("\"%1\" \"%2\"").arg(QDir::toNativeSeparators(
                QCoreApplication::applicationFilePath()), "%1");
}
const QString commandKey = "/shell/open/command/Default";

QString writeAssociations(const QStringList& types, const QStringList& selected)
{
    QSettings classes(classesRoot, QSettings::NativeFormat);
    const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
            + "/file-icons/v6";
    if (!selected.isEmpty() && !QDir().mkpath(dir))
        return dir;
    for (const auto& ext : selected) {
        const auto icon = dir + "/" + ext.mid(1) + ".ico";
        if (!saveModelFileIcon(ext.mid(1), icon))
            return icon;
    }
    for (const auto& ext : types) {
        const auto id = progId(ext);
        const auto value = handlers(ext) + id;
        const auto old = handlers(ext) + legacy;
        if (selected.contains(ext)) {
            const auto icon = dir + "/" + ext.mid(1) + ".ico";
            classes.setValue(id + "/Default", "Vexo " + ext.mid(1).toUpper() + " Model");
            classes.setValue(id + "/DefaultIcon/Default", "\"" + QDir::toNativeSeparators(icon) + "\",0");
            classes.setValue(id + commandKey, openCommand());
            classes.setValue(value, QStringLiteral(""));
        }
        else if (classes.contains(value) && classes.value(id + commandKey) == openCommand()) {
            classes.remove(value);
            classes.remove(id);
        }
        // Migrate the original shared handler without breaking existing default choices.
        if (classes.contains(old) && classes.value(legacy + commandKey) == openCommand())
            classes.remove(old);
    }
    classes.sync();
    if (classes.status() != QSettings::NoError)
        return classesRoot;

    // The Windows Default Apps page discovers per-user handlers through Capabilities.
    QSettings software("HKEY_CURRENT_USER\\Software", QSettings::NativeFormat);
    const QString capabilities = "Vexo/Capabilities";
    const QString registered = "RegisteredApplications/Vexo";
    if (!selected.isEmpty()) {
        software.setValue(registered, "Software\\Vexo\\Capabilities");
        software.setValue(capabilities + "/ApplicationName", "Vexo");
        software.setValue(capabilities + "/ApplicationDescription", "Vexo 3D Model Viewer");
        software.setValue(capabilities + "/ApplicationIcon",
                          QDir::toNativeSeparators(QCoreApplication::applicationFilePath()) + ",0");
        software.remove(capabilities + "/FileAssociations");
        for (const auto& ext : selected)
            software.setValue(capabilities + "/FileAssociations/" + ext, progId(ext));
    }
    else if (software.value(registered).toString() == "Software\\Vexo\\Capabilities") {
        software.remove(registered);
        software.remove(capabilities);
    }
    software.sync();
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return software.status() == QSettings::NoError ? QString() : registered;
}
#elif defined(Q_OS_LINUX)
QString desktopPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
            + "/applications/vexo-open.desktop";
}

QString writeAssociations(const QStringList&, const QStringList& mimeTypes)
{
    const auto path = desktopPath();
    const auto dir = QFileInfo(path).absolutePath();
    const bool install = !mimeTypes.isEmpty();
    if (install) {
        auto exe = QCoreApplication::applicationFilePath();
        if (exe.contains('\n') || exe.contains('\r') || !QDir().mkpath(dir))
            return path;
        // Desktop entries unescape string values before parsing Exec.
        exe.replace("\\", "\\\\").replace("\"", "\\\"").replace("$", "\\$")
                .replace(QChar(96), QString("\\") + QChar(96))
                .replace("\\", "\\\\").replace("%", "%%");
        const auto entry = QStringLiteral("[Desktop Entry]\nType=Application\nName=Vexo\n"
                                          "NoDisplay=true\nExec=\"%1\" %F\nMimeType=%2;\n")
                .arg(exe, mimeTypes.join(';')).toUtf8();
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(entry) != entry.size() || !file.commit())
            return path + "\n" + file.errorString();
    }
    else if (QFile::exists(path) && !QFile::remove(path))
        return path;

    QProcess refresh;
    if (!QDir(dir).exists())
        return {};
    refresh.start("update-desktop-database", QStringList{dir});
    if (!refresh.waitForFinished(5000) || refresh.exitStatus() != QProcess::NormalExit
            || refresh.exitCode() != 0)
        return localized("文件已更新，桌面缓存未刷新。请安装 desktop-file-utils 后重试。",
                         "File updated. Install desktop-file-utils and retry to refresh the cache.",
                         "Fichier mis à jour. Installez desktop-file-utils et réessayez.");
    return {};
}
#endif
}

QString fileAssociationTitle()
{
    return localized("文件打开方式", "File associations", "Associations de fichiers");
}

FileAssociations::FileAssociations(QWidget* parent) : QWidget(parent)
{
    auto layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    auto title = new QLabel(fileAssociationTitle(), this);
    title->setStyleSheet("font-size: 15pt; font-weight: bold;");
    layout->addWidget(title);
    auto hint = new QLabel(this);
    hint->setWordWrap(true);
    layout->addWidget(hint);
#if defined(VEXO_EXPLORER) || defined(Q_OS_LINUX)
    auto previews = new QCheckBox(this);
#ifdef VEXO_EXPLORER
    previews->setText(localized("在资源管理器中显示模型缩略图和预览窗格图像",
                                "Show model thumbnails and previews in File Explorer",
                                "Afficher les vignettes et aperçus dans l’Explorateur"));
    previews->setToolTip(localized(
        "立即应用于所有支持的模型格式，保留其他软件的预览。仅使用 Vexo 已生成的预览图。",
        "Applies immediately to all supported models. Uses saved Vexo images and keeps other providers.",
        "Utilise les images Vexo de tous les formats pris en charge et conserve les autres fournisseurs."));
#else
    previews->setText(localized("将已有的模型预览图写入文件管理器缩略图缓存",
                                "Share saved model thumbnails with the file manager",
                                "Partager les vignettes avec le gestionnaire de fichiers"));
    previews->setToolTip(localized(
        "立即应用于所有支持的模型格式。关闭后停止写入，已生成的缩略图由桌面管理。",
        "Applies immediately to all supported models. The desktop manages existing thumbnails.",
        "S’applique à tous les formats pris en charge. Le bureau gère les vignettes existantes."));
#endif
    previews->setChecked(FileManagerPreviews::enabled());
    layout->addWidget(previews);
    connect(previews, &QCheckBox::clicked, this, [this, previews](bool enable) {
        QStringList extensions;
        for (int row = 0; row < m_table->rowCount(); ++row)
            extensions << m_table->item(row, 0)->text();
        extensions.removeDuplicates();
        const auto result = FileManagerPreviews::setEnabled(enable, extensions);
        previews->setChecked(FileManagerPreviews::enabled());
        if (!result.success) {
            QMessageBox::warning(this, fileAssociationTitle(),
#ifdef VEXO_EXPLORER
                localized("无法更新资源管理器预览。请检查程序目录中的 vexo-preview.dll 和当前用户注册表权限。",
                          "Check vexo-preview.dll in the application folder and current user registry permissions.",
                          "Vérifiez vexo-preview.dll dans le dossier de Vexo et les droits sur le registre."));
#else
                localized("无法保存缩略图设置。", "Could not save thumbnail settings.",
                          "Impossible d’enregistrer les préférences des vignettes."));
#endif
            return;
        }
#ifdef VEXO_EXPLORER
        if (enable) {
            m_feedback->setText(localized(
                "缩略图已启用 %1 种扩展名，预览窗格已启用 %2 种。已跳过其他程序提供的预览。",
                "Thumbnails for %1 extensions, preview pane for %2. Existing providers were kept.",
                "Vignettes pour %1 extensions, aperçu pour %2. Fournisseurs existants conservés.")
                .arg(result.thumbnails).arg(result.previews));
            m_feedback->show();
            return;
        }
#endif
        m_feedback->setText(enable
                ? localized("已启用缩略图共享。", "Thumbnail sharing enabled.", "Partage des vignettes activé.")
                : localized("已关闭共享，系统可能暂时保留缓存的缩略图。",
                            "Sharing disabled. Cached thumbnails may remain visible.",
                            "Partage désactivé. Les vignettes en cache peuvent rester visibles."));
        m_feedback->show();
    });
#endif
    auto tools = new QHBoxLayout;
    auto search = new QLineEdit(this);
    search->setClearButtonEnabled(true);
    search->setPlaceholderText(localized("搜索扩展名、格式或用途", "Find extension, format or use", "Rechercher un format"));
    tools->addWidget(search, 1);
    layout->addLayout(tools);

    m_table = new QTableWidget(0, 4, this);
    layout->addWidget(m_table, 1);
    m_table->setHorizontalHeaderLabels({
        localized("扩展名", "Extension", "Extension"),
        localized("格式", "Format", "Format"),
        localized("用途", "Use", "Usage"),
        localized("状态", "Status", "État")
    });
    m_table->verticalHeader()->hide();
    m_table->setShowGrid(false);
    m_table->setAlternatingRowColors(true);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setIconSize(QSize(40, 40));
    m_table->verticalHeader()->setDefaultSectionSize(qMax(50, fontMetrics().height() * 2));
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    m_table->setColumnWidth(0, 94 + fontMetrics().horizontalAdvance(".blender"));
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_table->horizontalHeader()->setMinimumSectionSize(88);
    auto summary = new QHBoxLayout;
    m_count = new QLabel(this);
    summary->addWidget(m_count, 1);
    layout->addLayout(summary);
    auto details = new QLabel(this);
    details->setWordWrap(true);
    details->setTextFormat(Qt::PlainText);
    details->setMinimumHeight(fontMetrics().lineSpacing() * 2);
    layout->addWidget(details);

#ifdef Q_OS_WIN
    QSettings classes(classesRoot, QSettings::NativeFormat);
    hint->setText(localized("本页按钮立即生效。设置默认应用时，请在 Windows 中确认所选格式。",
                            "Use the buttons on this page. Confirm default choices in Windows.",
                            "Utilisez les boutons de cette page. Confirmez les choix dans Windows."));
#elif defined(Q_OS_LINUX)
    QMimeDatabase db;
    QFile file(desktopPath());
    if (file.open(QIODevice::ReadOnly)) {
        while (!file.atEnd()) {
            const auto line = QString::fromUtf8(file.readLine()).trimmed();
            if (line.startsWith("MimeType="))
                m_initial = line.mid(9).split(';');
        }
        m_initial.removeAll("");
    }
    hint->setText(localized("相同 MIME 类型的扩展名会一起勾选。灰色项表示系统未识别该模型类型。",
                            "Extensions sharing a MIME type change together. Unrecognized types are disabled.",
                            "Les extensions de même type MIME sont liées. Les types inconnus sont désactivés."));
#elif defined(Q_OS_MACOS)
    hint->setText(localized("勾选要默认使用 Vexo 的文件类型。macOS 可能要求确认。",
                            "Select types to open with Vexo by default. macOS may ask for confirmation.",
                            "Cochez les types à ouvrir avec Vexo. macOS peut demander une confirmation."));
    auto refresh = new QPushButton(localized("刷新注册", "Refresh", "Actualiser"), this);
    tools->addWidget(refresh);
    connect(refresh, &QPushButton::clicked, this, [this] {
        const auto url = CFBundleCopyBundleURL(CFBundleGetMainBundle());
        const auto status = LSRegisterURL(url, true);
        CFRelease(url);
        if (status != noErr)
            QMessageBox::warning(this, fileAssociationTitle(), QString::number(status));
        else
            m_count->setText(localized("已刷新注册", "Registration refreshed", "Inscription actualisée"));
    });
#endif
    for (auto format : AppModule::get()->ioSystem()->readerFormats()) {
        if (format == IO::Format_Image)
            continue;
        const auto formatName = IO::formatName(format);
        const auto id = IO::formatIdentifier(format);
        const auto name = QString::fromLatin1(formatName.data(), int(formatName.size()));
        const auto code = QString::fromLatin1(id.data(), int(id.size()));
        for (auto suffix : IO::formatFileSuffixes(format)) {
            const auto text = QString::fromLatin1(suffix.data(), int(suffix.size()));
            const auto ext = "." + text;
            QString key;
#ifdef Q_OS_WIN
            key = ext;
            for (const auto& handler : {progId(ext), legacy}) {
                if (classes.contains(handlers(ext) + handler)
                        && classes.value(handler + commandKey).toString() == openCommand()) {
                    m_initial << key;
                    break;
                }
            }
#elif defined(Q_OS_LINUX)
            const auto mime = db.mimeTypeForFile("model" + ext, QMimeDatabase::MatchExtension).name();
            if (mime.startsWith("model/") || mime.startsWith("application/x-blender")
                    || mime == "image/vnd.dxf" || mime == "application/sla"
                    || mime == "application/x-extension-stp" || mime == "application/x-3ds")
                key = mime;
#elif defined(Q_OS_MACOS)
            key = ext;
#endif
            const int row = m_table->rowCount();
            m_table->insertRow(row);
            auto item = new QTableWidgetItem(QIcon(QPixmap::fromImage(modelFileIcon(text, 128))), ext);
            item->setData(TypeKey, key);
            item->setData(SearchText, ext + " " + code + " " + name + " " + description(format));
            item->setToolTip(name + "\n" + description(format));
            if (!key.isEmpty())
                item->setCheckState(m_initial.contains(key) ? Qt::Checked : Qt::Unchecked);
            else
                item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
            m_table->setItem(row, 0, item);
            m_table->setItem(row, 1, new QTableWidgetItem(code));
            m_table->setItem(row, 2, new QTableWidgetItem(description(format)));
            m_table->setItem(row, 3, new QTableWidgetItem);
        }
    }
    m_table->sortItems(0);
    connect(m_table, &QTableWidget::currentCellChanged, this, [=](int row) {
        auto item = m_table->item(row, 0);
        details->setText(item ? item->text() + "   ·   " + item->toolTip() : QString());
    });
    connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* changed) {
        if (changed->column() != 0)
            return;
        QSignalBlocker block(m_table);
        for (int i = 0; i < m_table->rowCount(); ++i) {
            auto item = m_table->item(i, 0);
            if (item->data(TypeKey) == changed->data(TypeKey))
                item->setCheckState(changed->checkState());
        }
        updateStatus();
    });
    connect(search, &QLineEdit::textChanged, this, [=](const QString& query) {
        int first = -1;
        for (int i = 0; i < m_table->rowCount(); ++i) {
            const bool match = m_table->item(i, 0)->data(SearchText).toString()
                    .contains(query.trimmed(), Qt::CaseInsensitive);
            m_table->setRowHidden(i, !match);
            if (match && first < 0)
                first = i;
        }
        m_table->setCurrentCell(first, 0);
        if (first < 0)
            details->setText(localized("没有匹配的格式", "No matching formats", "Aucun résultat"));
    });
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    auto batch = [&](const QString& label, Qt::CheckState state) {
        auto button = new QPushButton(label, this);
        button->setAutoDefault(false);
        tools->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, state] {
            for (int i = 0; i < m_table->rowCount(); ++i) {
                auto item = m_table->item(i, 0);
                if (!m_table->isRowHidden(i) && !item->data(TypeKey).toString().isEmpty())
                    item->setCheckState(state);
            }
        });
    };
    batch(localized("全选", "Select all", "Tout cocher"), Qt::Checked);
    batch(localized("清空", "Clear", "Décocher"), Qt::Unchecked);
#endif
    m_feedback = new QLabel(this);
    m_feedback->setWordWrap(true);
    m_feedback->hide();
    layout->addWidget(m_feedback);
    auto actions = new QHBoxLayout;
    actions->addStretch();
    layout->addLayout(actions);
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    auto save = new QPushButton(localized("应用注册更改", "Apply registration", "Appliquer les associations"), this);
    save->setAutoDefault(false);
    actions->addWidget(save);
    connect(save, &QPushButton::clicked, this, [this]{ apply(false); });
#endif
    m_default = new QPushButton(localized("设为默认打开方式", "Set as default", "Définir par défaut"), this);
    m_default->setAutoDefault(false);
    if (vexoTheme()->isDark()) {
        m_default->setStyleSheet(
            "QPushButton {background:#11685f;color:white;padding:6px 14px;border-radius:6px;border:1px solid transparent;}"
            "QPushButton:hover {background:#147e72;} QPushButton:pressed {background:#095449;}"
            "QPushButton:disabled {background:#39424e;color:#aab1bc;}");
    }
    else {
        m_default->setStyleSheet(
            "QPushButton {background:#0f766e;color:white;padding:6px 14px;border-radius:6px;border:1px solid transparent;}"
            "QPushButton:hover {background:#0b8177;border-color:#0b8177;} QPushButton:pressed {background:#0a5d56;}"
            "QPushButton:disabled {background:#e5ecf2;color:#9aa8b6;border-color:#dbe3ec;}");
    }
    actions->addWidget(m_default);
    connect(m_default, &QPushButton::clicked, this, [this]{ apply(true); });
    updateStatus();
    m_table->setCurrentCell(0, 0);
}

void FileAssociations::updateStatus()
{
    QSignalBlocker block(m_table);
    int count = 0;
    for (int i = 0; i < m_table->rowCount(); ++i) {
        auto item = m_table->item(i, 0);
        const auto key = item->data(TypeKey).toString();
        const bool checked = item->checkState() == Qt::Checked;
        const bool changed = checked != m_initial.contains(key);
        count += checked;
        auto status = m_table->item(i, 3);
#ifdef Q_OS_MACOS
        status->setText(localized("已声明", "Declared", "Déclaré"));
#else
        if (key.isEmpty())
            status->setText(localized("不可用", "Unavailable", "Indisponible"));
        else if (changed)
            status->setText(checked ? localized("待注册", "To add", "À ajouter")
                                    : localized("待移除", "To remove", "À retirer"));
        else
            status->setText(checked ? localized("已注册", "Registered", "Inscrit")
                                    : localized("未注册", "Not registered", "Non inscrit"));
        status->setForeground(changed
                              ? QBrush(vexoTheme()->color(Theme::Color::Status_Warning))
                              : checked ? QBrush(vexoTheme()->color(Theme::Color::Status_Success)) : QBrush());
#endif
    }
    m_default->setEnabled(count > 0);
    m_feedback->hide();
    m_count->setText(localized("已选 %1 / %2 个扩展名", "%1 of %2 extensions selected",
                               "%1 extensions sur %2 sélectionnées").arg(count).arg(m_table->rowCount()));
}

void FileAssociations::reset()
{
    QSignalBlocker block(m_table);
    for (int i = 0; i < m_table->rowCount(); ++i) {
        auto item = m_table->item(i, 0);
        if (!item->data(TypeKey).toString().isEmpty())
            item->setCheckState(Qt::Unchecked);
    }
    updateStatus();
}

void FileAssociations::apply(bool makeDefault)
{
    QStringList types, selected;
    for (int i = 0; i < m_table->rowCount(); ++i) {
        auto item = m_table->item(i, 0);
        const auto key = item->data(TypeKey).toString();
        if (key.isEmpty() || types.contains(key))
            continue;
        types << key;
        const bool checked = item->checkState() == Qt::Checked;
        if (checked)
            selected << key;
    }
    if (makeDefault && selected.isEmpty())
        return;
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    // Setting defaults is additive. Only the explicit registration action removes handlers.
    auto registered = selected;
    if (makeDefault) {
        for (const auto& key : m_initial) {
            if (!registered.contains(key))
                registered << key;
        }
    }
    const auto error = writeAssociations(types, registered);
    if (!error.isEmpty()) {
        QMessageBox::warning(this, fileAssociationTitle(),
            localized("无法更新文件打开方式。", "Could not update associations.",
                      "Impossible de modifier les associations.") + "\n" + error);
        return;
    }
    m_initial = registered;
    updateStatus();
    m_feedback->setText(localized("注册更改已应用。", "Registration updated.", "Associations mises à jour."));
    m_feedback->show();
    if (!makeDefault)
        return;
#endif
#ifdef Q_OS_WIN
    const bool opened = QDesktopServices::openUrl(QUrl("ms-settings:defaultapps?registeredAppUser=Vexo"))
            || QDesktopServices::openUrl(QUrl("ms-settings:defaultapps"));
    m_feedback->setText(opened
        ? localized("已注册。请在 Windows 默认应用中选择 Vexo 并确认对应扩展名。",
                    "Registered. Confirm the extensions for Vexo in Windows Default apps.",
                    "Confirmez les extensions de Vexo dans les applications par défaut de Windows.")
        : localized("已注册。请手动打开 Windows 设置 → 应用 → 默认应用。",
                    "Registered. Open Windows Settings → Apps → Default apps.",
                    "Ouvrez Paramètres → Applications → Applications par défaut."));
#elif defined(Q_OS_LINUX)
    QStringList arguments{"default", "vexo-open.desktop"};
    arguments.append(selected);
    QProcess process;
    process.start("xdg-mime", arguments);
    const bool ok = process.waitForFinished(5000) && process.exitStatus() == QProcess::NormalExit
            && process.exitCode() == 0;
    m_feedback->setText(ok
        ? localized("已提交默认应用设置，请在文件管理器中确认。", "Default requested. Check your file manager.",
                    "Demande envoyée. Vérifiez le gestionnaire de fichiers.")
        : localized("未能设置默认应用，请检查 xdg-utils。", "Could not set defaults. Check xdg-utils.",
                    "Échec de la demande. Vérifiez xdg-utils."));
#elif defined(Q_OS_MACOS)
    const auto bundle = CFBundleGetIdentifier(CFBundleGetMainBundle());
    QStringList failed;
    for (const auto& ext : selected) {
        const auto suffix = ext.mid(1).toCFString();
        const auto type = UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, suffix, nullptr);
        if (!bundle || !type || LSSetDefaultRoleHandlerForContentType(type, kLSRolesViewer, bundle) != noErr)
            failed << ext;
        if (type)
            CFRelease(type);
        CFRelease(suffix);
    }
    m_feedback->setText(failed.isEmpty()
        ? localized("已提交默认应用设置。", "Default requested.", "Demande envoyée.")
        : localized("未能设置：", "Failed: ", "Échec : ") + failed.join(", "));
    m_feedback->show();
#endif
}
}
