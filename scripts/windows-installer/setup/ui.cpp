#include "ui.h"

#include "install.h"
#include "registry.h"
#include "util.h"

#include <algorithm>
#include <cwchar>
#include <memory>
#include <thread>

namespace vexo {
namespace {

constexpr COLORREF kColorBg = RGB(255, 255, 255);
constexpr COLORREF kColorText = RGB(29, 38, 48);
constexpr COLORREF kColorMuted = RGB(95, 107, 122);
constexpr COLORREF kColorAccent = RGB(17, 104, 95);
constexpr COLORREF kColorError = RGB(190, 45, 45);
constexpr COLORREF kColorLine = RGB(226, 231, 236);

constexpr int kIdEditPath = 1001;
constexpr int kIdBrowse = 1002;
constexpr int kIdDesktop = 1003;
constexpr int kIdStartMenu = 1004;
constexpr int kIdAssociations = 1005;
constexpr int kIdPurgeData = 1006;
constexpr int kIdDetails = 1007;

constexpr wchar_t kInstallerClass[] = L"VexoInstallerWindow";
constexpr wchar_t kUninstallerClass[] = L"VexoUninstallerWindow";

struct FontSet {
    HFONT title = nullptr;
    HFONT subtitle = nullptr;
    HFONT body = nullptr;
    HFONT bodyBold = nullptr;
    HFONT smallText = nullptr;
    HFONT button = nullptr;
    HFONT glyph = nullptr;
    HFONT info = nullptr;
};

HFONT MakeFont(UINT dpi, int size10, int weight, const wchar_t* face)
{
    LOGFONTW logFont{};
    logFont.lfHeight = -MulDiv(size10, static_cast<int>(dpi), 720);
    logFont.lfWeight = weight;
    logFont.lfCharSet = DEFAULT_CHARSET;
    logFont.lfQuality = CLEARTYPE_QUALITY;
    wcscpy_s(logFont.lfFaceName, LF_FACESIZE, face);
    return CreateFontIndirectW(&logFont);
}

FontSet MakeFonts(UINT dpi)
{
    const wchar_t* uiFace = L"Microsoft YaHei UI";
    FontSet fonts;
    fonts.title = MakeFont(dpi, 195, FW_SEMIBOLD, uiFace);
    fonts.subtitle = MakeFont(dpi, 95, FW_NORMAL, uiFace);
    fonts.body = MakeFont(dpi, 95, FW_NORMAL, uiFace);
    fonts.bodyBold = MakeFont(dpi, 95, FW_SEMIBOLD, uiFace);
    fonts.smallText = MakeFont(dpi, 85, FW_NORMAL, uiFace);
    fonts.button = MakeFont(dpi, 95, FW_NORMAL, uiFace);
    fonts.glyph = MakeFont(dpi, 270, FW_BOLD, L"Segoe UI Symbol");
    fonts.info = MakeFont(dpi, 125, FW_SEMIBOLD, uiFace);
    return fonts;
}

void DeleteFonts(FontSet& fonts)
{
    for (HFONT* font : {&fonts.title, &fonts.subtitle, &fonts.body, &fonts.bodyBold,
                        &fonts.smallText, &fonts.button, &fonts.glyph, &fonts.info}) {
        if (*font) {
            DeleteObject(*font);
            *font = nullptr;
        }
    }
}

void ApplyFont(HWND control, HFONT font)
{
    if (control && font)
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
}

HICON LoadScaledIcon(HINSTANCE instance, int size)
{
    return static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, size, size, LR_DEFAULTCOLOR));
}

std::wstring GetControlText(HWND control)
{
    if (!control)
        return {};
    const int length = GetWindowTextLengthW(control);
    std::wstring text(static_cast<size_t>(length) + 1, L'\0');
    GetWindowTextW(control, text.data(), length + 1);
    text.resize(length);
    return text;
}

std::wstring WrapText(const std::wstring& text, size_t width)
{
    std::wstring result;
    size_t column = 0;
    for (wchar_t ch : text) {
        if (ch == L'\n') {
            result.push_back(ch);
            column = 0;
            continue;
        }
        if (column >= width) {
            result.push_back(L'\n');
            column = 0;
        }
        result.push_back(ch);
        ++column;
    }
    return result;
}

void SetDefaultButtonStyle(HWND button, bool isDefault)
{
    if (!button)
        return;
    const LONG_PTR style = GetWindowLongPtrW(button, GWL_STYLE);
    const LONG_PTR next = isDefault ? (style | BS_DEFPUSHBUTTON) : ((style & ~BS_DEFPUSHBUTTON) | BS_PUSHBUTTON);
    if (next == style)
        return;
    SetWindowLongPtrW(button, GWL_STYLE, next);
    SetWindowPos(button, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

bool RegisterWindowClass(HINSTANCE instance, const wchar_t* name, WNDPROC proc)
{
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                             GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
    wc.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    wc.lpszClassName = name;
    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return false;
    return true;
}

constexpr DWORD kWindowStyle = WS_CAPTION | WS_SYSMENU;
constexpr DWORD kWindowExStyle = WS_EX_APPWINDOW | WS_EX_CONTROLPARENT;

void SizeAndCenterWindow(int clientWidth, int clientHeight, UINT dpi, int& x, int& y, int& width, int& height)
{
    RECT rect{0, 0, MulDiv(clientWidth, static_cast<int>(dpi), 96),
              MulDiv(clientHeight, static_cast<int>(dpi), 96)};
    AdjustWindowRectExForDpi(&rect, kWindowStyle, FALSE, kWindowExStyle, dpi);
    width = rect.right - rect.left;
    height = rect.bottom - rect.top;
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    x = work.left + ((work.right - work.left) - width) / 2;
    y = work.top + ((work.bottom - work.top) - height) / 2;
    if (x < work.left)
        x = work.left;
    if (y < work.top)
        y = work.top;
}

void OpenLicenseFile(HWND owner)
{
    std::vector<unsigned char> data;
    if (!ReadEmbeddedResource(kResLicense, data)) {
        MessageBoxW(owner, Loc(L"安装包中未找到许可协议文本。", L"The license text was not found in the installer.",
                               L"Le texte de la licence est introuvable dans le programme d'installation."),
                    L"Vexo", MB_OK | MB_ICONWARNING);
        return;
    }
    const std::wstring tempDir = GetTempDir();
    const std::wstring path = tempDir.empty() ? std::wstring{} : JoinPath(tempDir, L"Vexo-LICENSE.txt");
    if (path.empty() || !WriteAllBytes(path, data.data(), data.size())) {
        MessageBoxW(owner, Loc(L"无法显示许可协议：无法写入临时文件。",
                               L"Could not display the license: unable to write a temporary file.",
                               L"Impossible d'afficher la licence : écriture du fichier temporaire impossible."),
                    L"Vexo", MB_OK | MB_ICONWARNING);
        return;
    }
    const HINSTANCE result = ShellExecuteW(owner, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) <= 32) {
        MessageBoxW(owner, (std::wstring(Loc(L"无法打开许可协议文件：\n",
                                             L"Could not open the license file:\n",
                                             L"Impossible d'ouvrir le fichier de licence :\n")) + path).c_str(),
                    L"Vexo", MB_OK | MB_ICONWARNING);
    }
}

// ---------------------------------------------------------------------------
// Installer window
// ---------------------------------------------------------------------------

class InstallerWindow {
public:
    InstallerWindow(HINSTANCE instance, const InstallerStartInfo& start)
        : m_instance(instance), m_start(start), m_installDir(start.installDir)
    {
    }

    int Run();

private:
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam);
    bool OnCreate();
    void OnDestroy();
    void OnDpiChanged(UINT newDpi, const RECT* suggested);

    int S(int value) const { return MulDiv(value, static_cast<int>(m_dpi), 96); }
    void Place(HWND control, int x, int y, int w, int h);
    HWND MakeStatic(const wchar_t* text, DWORD style, int id = 0);
    HWND MakeButton(const wchar_t* text, DWORD style, int id);
    HWND MakeEdit(int id);
    HWND MakeLink(const wchar_t* text, int id);

    void RebuildFonts();
    void RebuildHeaderIcon();
    void ApplyAllFonts();
    void ApplyLanguage();
    void RefreshHeader();
    void Layout();
    void SetStatus(const std::wstring& text, COLORREF color);
    void SetProgress(int value);
    void UpdateBusyStatus(int percent);
    void SetBusy(bool busy);
    void StartInstall();
    void BrowseFolder();
    void EnterFinish(bool ok, const WorkerResult& result);
    void FinishAndClose();
    void ShowMainControls(bool show);
    void ShowFinishControls(bool show);
    void ShowDetailsControls(bool show);
    void SetHeader(const std::wstring& title, const std::wstring& subtitle);
    void EnterDetails();
    void LeaveDetails();
    void AppendDetail(const std::wstring& text);
    void ClearDetail();
    void UpdateDetailsButton();

    HINSTANCE m_instance = nullptr;
    HWND m_hwnd = nullptr;
    InstallerStartInfo m_start;
    UINT m_dpi = 96;
    FontSet m_fonts;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_accentBrush = nullptr;
    HBRUSH m_lineBrush = nullptr;
    HICON m_headerIcon = nullptr;

    HWND m_lblTitle = nullptr;
    HWND m_lblSubtitle = nullptr;
    HWND m_icoHeader = nullptr;

    HWND m_lblPath = nullptr;
    HWND m_editPath = nullptr;
    HWND m_btnBrowse = nullptr;
    HWND m_lblPathHint = nullptr;
    HWND m_grpOptions = nullptr;
    HWND m_chkDesktop = nullptr;
    HWND m_chkStart = nullptr;
    HWND m_chkAssoc = nullptr;
    HWND m_lblAssocHint = nullptr;
    HWND m_linkLicense = nullptr;
    HWND m_lblLanguage = nullptr;
    HWND m_comboLanguage = nullptr;
    HWND m_lblStatus = nullptr;
    HWND m_progress = nullptr;
    HWND m_btnInstall = nullptr;
    HWND m_btnCancel = nullptr;
    HWND m_btnDetails = nullptr;

    HWND m_finishGlyph = nullptr;
    HWND m_finishInfo = nullptr;
    HWND m_finishPath = nullptr;
    HWND m_chkRun = nullptr;
    HWND m_btnFinish = nullptr;

    HWND m_editDetail = nullptr;
    HWND m_btnDetailsBack = nullptr;

    std::wstring m_installDir;
    std::wstring m_detailContent;
    std::wstring m_titleText;
    std::wstring m_subtitleText;
    COLORREF m_statusColor = kColorMuted;
    int m_currentPercent = 0;
    bool m_busy = false;
    bool m_finishPage = false;
    bool m_detailsPage = false;
    bool m_failed = false;
    bool m_showDetailsButton = false;
};

LRESULT CALLBACK InstallerWindow::WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    InstallerWindow* self = reinterpret_cast<InstallerWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<InstallerWindow*>(create->lpCreateParams);
        self->m_hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return TRUE;
    }
    if (!self)
        return DefWindowProcW(hwnd, message, wParam, lParam);
    const LRESULT result = self->HandleMessage(message, wParam, lParam);
    if (message == WM_NCDESTROY)
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
    return result;
}

int InstallerWindow::Run()
{
    if (!RegisterWindowClass(m_instance, kInstallerClass, &InstallerWindow::WindowProc))
        return 1;
    m_dpi = GetDpiForSystem();
    int x = 0, y = 0, width = 0, height = 0;
    SizeAndCenterWindow(620, 486, m_dpi, x, y, width, height);
    m_hwnd = CreateWindowExW(kWindowExStyle, kInstallerClass, L"Vexo", kWindowStyle,
                             x, y, width, height, nullptr, nullptr, m_instance, this);
    if (!m_hwnd)
        return 1;
    ShowWindow(m_hwnd, SW_SHOW);
    UpdateWindow(m_hwnd);
    if (m_editPath) {
        SetFocus(m_editPath);
        SendMessageW(m_editPath, EM_SETSEL, 0, -1);
    }

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (m_hwnd && (message.hwnd == m_hwnd || IsChild(m_hwnd, message.hwnd)) &&
            IsDialogMessageW(m_hwnd, &message))
            continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}

HWND InstallerWindow::MakeStatic(const wchar_t* text, DWORD style, int id)
{
    return CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_NOPREFIX | style,
                           0, 0, 0, 0, m_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                           m_instance, nullptr);
}

HWND InstallerWindow::MakeButton(const wchar_t* text, DWORD style, int id)
{
    return CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style,
                           0, 0, 0, 0, m_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                           m_instance, nullptr);
}

HWND InstallerWindow::MakeEdit(int id)
{
    return CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                           0, 0, 0, 0, m_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                           m_instance, nullptr);
}

HWND InstallerWindow::MakeLink(const wchar_t* text, int id)
{
    return CreateWindowExW(0, L"SysLink", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                           0, 0, 0, 0, m_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                           m_instance, nullptr);
}

bool InstallerWindow::OnCreate()
{
    m_dpi = GetDpiForWindow(m_hwnd);
    if (m_dpi == 0)
        m_dpi = 96;
    m_bgBrush = CreateSolidBrush(kColorBg);
    m_accentBrush = CreateSolidBrush(kColorAccent);
    m_lineBrush = CreateSolidBrush(kColorLine);
    m_fonts = MakeFonts(m_dpi);
    if (!m_bgBrush || !m_accentBrush || !m_lineBrush)
        return false;

    m_lblTitle = MakeStatic(L"", SS_LEFT);
    m_lblSubtitle = MakeStatic(L"", SS_LEFT);
    m_icoHeader = MakeStatic(L"", SS_ICON | SS_CENTERIMAGE);
    m_lblPath = MakeStatic(L"", SS_LEFT);
    m_editPath = MakeEdit(kIdEditPath);
    m_btnBrowse = MakeButton(L"", BS_PUSHBUTTON, kIdBrowse);
    m_lblPathHint = MakeStatic(L"", SS_LEFT);
    m_grpOptions = MakeButton(L"", BS_GROUPBOX, 0);
    m_chkDesktop = MakeButton(L"", BS_AUTOCHECKBOX, kIdDesktop);
    m_chkStart = MakeButton(L"", BS_AUTOCHECKBOX, kIdStartMenu);
    m_chkAssoc = MakeButton(L"", BS_AUTOCHECKBOX, kIdAssociations);
    m_lblAssocHint = MakeStatic(L"", SS_LEFT);
    m_linkLicense = MakeLink(L"", 0);
    m_lblLanguage = MakeStatic(L"", SS_RIGHT);
    m_comboLanguage = CreateWindowExW(0, L"COMBOBOX", nullptr,
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
                                      0, 0, 0, 0, m_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(1008)),
                                      m_instance, nullptr);
    m_lblStatus = MakeStatic(L"", SS_LEFT | SS_ENDELLIPSIS);
    m_progress = CreateWindowExW(0, PROGRESS_CLASSW, nullptr, WS_CHILD | PBS_SMOOTH,
                                 0, 0, 0, 0, m_hwnd, nullptr, m_instance, nullptr);
    m_btnInstall = MakeButton(L"", BS_DEFPUSHBUTTON, IDOK);
    m_btnCancel = MakeButton(L"", BS_PUSHBUTTON, IDCANCEL);
    m_btnDetails = MakeButton(L"", BS_PUSHBUTTON, kIdDetails);

    m_finishGlyph = MakeStatic(L"✓", SS_LEFT);
    m_finishInfo = MakeStatic(L"", SS_LEFT);
    m_finishPath = MakeStatic(L"", SS_LEFT);
    m_chkRun = MakeButton(L"", BS_AUTOCHECKBOX, 0);
    m_btnFinish = MakeButton(L"", BS_PUSHBUTTON, IDOK);

    m_editDetail = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                   WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                   0, 0, 0, 0, m_hwnd, nullptr, m_instance, nullptr);
    m_btnDetailsBack = MakeButton(L"", BS_DEFPUSHBUTTON, IDCANCEL);

    if (!m_lblTitle || !m_lblSubtitle || !m_icoHeader || !m_lblPath || !m_editPath || !m_btnBrowse ||
        !m_lblPathHint || !m_grpOptions || !m_chkDesktop || !m_chkStart || !m_chkAssoc ||
        !m_lblAssocHint || !m_linkLicense || !m_lblLanguage || !m_comboLanguage || !m_lblStatus ||
        !m_progress || !m_btnInstall || !m_btnCancel || !m_btnDetails || !m_finishGlyph ||
        !m_finishInfo || !m_finishPath || !m_chkRun || !m_btnFinish || !m_editDetail || !m_btnDetailsBack) {
        return false;
    }

    SendMessageW(m_progress, PBM_SETRANGE32, 0, 100);
    SendMessageW(m_progress, PBM_SETPOS, 0, 0);
    SendMessageW(m_editDetail, EM_SETLIMITTEXT, 0x7FFFFFFE, 0);
    for (UiLanguage language : {UiLanguage::Chinese, UiLanguage::English, UiLanguage::French})
        SendMessageW(m_comboLanguage, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LanguageName(language)));
    SendMessageW(m_comboLanguage, CB_SETCURSEL, static_cast<WPARAM>(LanguageIndex(GetLanguage())), 0);
    SendMessageW(m_chkDesktop, BM_SETCHECK, m_start.initialDesktop ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(m_chkStart, BM_SETCHECK, m_start.initialStartMenu ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(m_chkAssoc, BM_SETCHECK, m_start.initialAssociations ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(m_chkRun, BM_SETCHECK, m_start.initialRun ? BST_CHECKED : BST_UNCHECKED, 0);
    SetWindowTextW(m_editPath, m_start.installDir.c_str());
    EnableWindow(m_editPath, m_start.upgrade ? FALSE : TRUE);
    EnableWindow(m_btnBrowse, m_start.upgrade ? FALSE : TRUE);

    RebuildFonts();
    RebuildHeaderIcon();
    ApplyLanguage();
    ShowFinishControls(false);
    ShowDetailsControls(false);
    ShowMainControls(true);
    ShowWindow(m_progress, SW_HIDE);
    ShowWindow(m_btnDetails, SW_HIDE);
    Layout();
    return true;
}

void InstallerWindow::RebuildFonts()
{
    FontSet next = MakeFonts(m_dpi);
    FontSet old = m_fonts;
    m_fonts = next;
    ApplyAllFonts();
    DeleteFonts(old);
}

void InstallerWindow::ApplyAllFonts()
{
    ApplyFont(m_lblTitle, m_fonts.title);
    ApplyFont(m_lblSubtitle, m_fonts.subtitle);
    ApplyFont(m_lblPath, m_fonts.bodyBold);
    ApplyFont(m_editPath, m_fonts.body);
    ApplyFont(m_btnBrowse, m_fonts.button);
    ApplyFont(m_lblPathHint, m_fonts.smallText);
    ApplyFont(m_grpOptions, m_fonts.bodyBold);
    ApplyFont(m_chkDesktop, m_fonts.body);
    ApplyFont(m_chkStart, m_fonts.body);
    ApplyFont(m_chkAssoc, m_fonts.body);
    ApplyFont(m_lblAssocHint, m_fonts.smallText);
    ApplyFont(m_linkLicense, m_fonts.smallText);
    ApplyFont(m_lblLanguage, m_fonts.smallText);
    ApplyFont(m_comboLanguage, m_fonts.smallText);
    ApplyFont(m_lblStatus, m_fonts.smallText);
    ApplyFont(m_btnInstall, m_fonts.button);
    ApplyFont(m_btnCancel, m_fonts.button);
    ApplyFont(m_btnDetails, m_fonts.button);
    ApplyFont(m_finishGlyph, m_fonts.glyph);
    ApplyFont(m_finishInfo, m_fonts.info);
    ApplyFont(m_finishPath, m_fonts.smallText);
    ApplyFont(m_chkRun, m_fonts.body);
    ApplyFont(m_btnFinish, m_fonts.button);
    ApplyFont(m_editDetail, m_fonts.body);
    ApplyFont(m_btnDetailsBack, m_fonts.button);
}

void InstallerWindow::RefreshHeader()
{
    if (m_detailsPage) {
        SetHeader(Loc(L"安装详细信息", L"Installation details", L"Détails de l'installation"),
                  std::wstring(Loc(L"安装过程记录", L"Installation log", L"Journal d'installation")) +
                      L" · Vexo " + kVersion);
        return;
    }
    if (m_finishPage) {
        SetHeader(Loc(L"安装完成", L"Installation complete", L"Installation terminée"),
                  Loc(L"Vexo 已成功安装。", L"Vexo was installed successfully.", L"Vexo a été installé avec succès."));
        return;
    }
    std::wstring title;
    std::wstring subtitle;
    if (m_start.upgrade) {
        title = Loc(L"升级 Vexo", L"Upgrade Vexo", L"Mettre à jour Vexo");
        if (m_start.previousVersion.empty()) {
            subtitle = std::wstring(Loc(L"检测到现有安装，将升级到 ",
                                        L"Existing installation detected; upgrading to ",
                                        L"Installation existante détectée ; mise à jour vers ")) +
                       kVersion + Loc(L"。", L".", L".");
        } else {
            subtitle = std::wstring(Loc(L"已安装版本 ", L"Installed version ", L"Version installée ")) +
                       m_start.previousVersion +
                       Loc(L"，将升级到 ", L"; upgrading to ", L" ; mise à jour vers ") + kVersion +
                       Loc(L"。", L".", L".");
        }
    } else {
        title = Loc(L"安装 Vexo", L"Install Vexo", L"Installer Vexo");
        subtitle = std::wstring(Loc(L"版本 ", L"Version ", L"Version ")) + kVersion +
                   Loc(L"  ·  轻量级三维模型查看与转换工具",
                       L"  ·  Lightweight 3D model viewer and converter",
                       L"  ·  Visionneuse et convertisseur 3D léger");
    }
    SetHeader(title, subtitle);
}

void InstallerWindow::ApplyLanguage()
{
    SetWindowTextW(m_hwnd, Loc(L"Vexo 安装程序", L"Vexo Setup", L"Programme d'installation de Vexo"));
    if (m_comboLanguage)
        SendMessageW(m_comboLanguage, CB_SETCURSEL, static_cast<WPARAM>(LanguageIndex(GetLanguage())), 0);
    SetWindowTextW(m_lblPath, Loc(L"安装位置", L"Install location", L"Dossier d'installation"));
    SetWindowTextW(m_btnBrowse, Loc(L"浏览...", L"Browse...", L"Parcourir..."));
    if (m_start.upgrade) {
        SetWindowTextW(m_lblPathHint, Loc(L"将就地升级现有安装。",
                                         L"The existing installation will be upgraded in place.",
                                         L"L'installation existante sera mise à jour sur place."));
    } else {
        SetWindowTextW(m_lblPathHint, Loc(L"默认安装到当前用户目录，无需管理员权限。",
                                         L"Installs for the current user by default; administrator rights are not required.",
                                         L"Installation pour l'utilisateur actuel par défaut, sans droits administrateur."));
    }
    SetWindowTextW(m_grpOptions, Loc(L"安装选项", L"Install options", L"Options d'installation"));
    SetWindowTextW(m_chkDesktop, Loc(L"创建桌面快捷方式", L"Create a desktop shortcut",
                                     L"Créer un raccourci sur le Bureau"));
    SetWindowTextW(m_chkStart, Loc(L"创建开始菜单快捷方式", L"Create Start Menu shortcuts",
                                   L"Créer les raccourcis du menu Démarrer"));
    SetWindowTextW(m_chkAssoc, Loc(L"注册为三维模型文件的“打开方式”",
                                   L"Register as an \"Open with\" handler for 3D files",
                                   L"Enregistrer comme application d'ouverture pour les fichiers 3D"));
    SetWindowTextW(m_lblAssocHint,
                   Loc(L"写入当前用户的“打开方式”列表，不会自动更改系统默认应用。",
                       L"Adds Vexo to the current user's Open with list; default apps are not changed automatically.",
                       L"Ajoute Vexo à « Ouvrir avec » ; les applications par défaut ne changent pas."));
    SetWindowTextW(m_linkLicense,
                   Loc(L"继续安装即表示你接受 <a href=\"license\">BSD 2-Clause 许可协议</a>。",
                       L"By continuing, you accept the <a href=\"license\">BSD 2-Clause License</a>.",
                       L"En continuant, vous acceptez la <a href=\"license\">licence BSD 2-Clause</a>."));
    SetWindowTextW(m_lblLanguage, Loc(L"语言：", L"Language:", L"Langue :"));
    SetWindowTextW(m_btnInstall, m_start.upgrade ? Loc(L"升级", L"Upgrade", L"Mettre à jour")
                                                 : Loc(L"安装", L"Install", L"Installer"));
    SetWindowTextW(m_btnCancel, Loc(L"取消", L"Cancel", L"Annuler"));
    SetWindowTextW(m_btnDetails, Loc(L"查看详细信息", L"View details", L"Voir les détails"));
    SetWindowTextW(m_btnDetailsBack, Loc(L"返回", L"Back", L"Retour"));
    SetWindowTextW(m_chkRun, Loc(L"立即运行 Vexo", L"Launch Vexo now", L"Lancer Vexo maintenant"));
    SetWindowTextW(m_btnFinish, Loc(L"完成", L"Finish", L"Terminer"));
    SetWindowTextW(m_finishInfo, (L"Vexo " + std::wstring(kVersion) +
                                  Loc(L" 已成功安装。", L" has been installed successfully.",
                                      L" a été installé avec succès.")).c_str());
    SetWindowTextW(m_finishPath, WrapText(std::wstring(Loc(L"安装位置：", L"Install location: ",
                                                               L"Dossier d'installation : ")) +
                                              m_installDir,
                                          54).c_str());
    RefreshHeader();
    if (m_failed)
        SetStatus(Loc(L"安装失败。", L"Installation failed.", L"Échec de l'installation."), kColorError);
    else if (m_busy)
        UpdateBusyStatus(m_currentPercent);
    else
        SetStatus(L"", kColorMuted);
    InvalidateRect(m_hwnd, nullptr, TRUE);
}

void InstallerWindow::RebuildHeaderIcon()
{
    if (m_headerIcon) {
        DestroyIcon(m_headerIcon);
        m_headerIcon = nullptr;
    }
    m_headerIcon = LoadScaledIcon(m_instance, S(62));
    if (m_icoHeader)
        SendMessageW(m_icoHeader, STM_SETICON, reinterpret_cast<WPARAM>(m_headerIcon), 0);
}

void InstallerWindow::Place(HWND control, int x, int y, int w, int h)
{
    if (control)
        MoveWindow(control, S(x), S(y), S(w), S(h), TRUE);
}

void InstallerWindow::Layout()
{
    Place(m_lblTitle, 32, 24, 472, 40);
    Place(m_lblSubtitle, 32, 64, 472, 22);
    Place(m_icoHeader, 522, 20, 64, 64);
    Place(m_editDetail, 32, 104, 556, 292);
    Place(m_btnDetailsBack, 488, 438, 100, 32);

    Place(m_lblPath, 32, 106, 552, 22);
    Place(m_editPath, 32, 132, 454, 28);
    Place(m_btnBrowse, 496, 132, 92, 28);
    Place(m_lblPathHint, 32, 164, 556, 20);
    Place(m_grpOptions, 32, 192, 556, 128);
    Place(m_chkDesktop, 48, 216, 500, 24);
    Place(m_chkStart, 48, 244, 500, 24);
    Place(m_chkAssoc, 48, 272, 500, 24);
    Place(m_lblAssocHint, 66, 296, 502, 20);
    Place(m_linkLicense, 32, 330, 352, 22);
    Place(m_lblLanguage, 390, 330, 82, 22);
    Place(m_comboLanguage, 478, 326, 110, 150);
    Place(m_lblStatus, 32, 356, 556, 20);
    Place(m_progress, 32, 382, 556, 12);
    Place(m_btnCancel, 392, 438, 88, 32);
    Place(m_btnInstall, 488, 438, 100, 32);
    Place(m_btnDetails, 32, 438, 132, 32);

    Place(m_finishGlyph, 32, 108, 48, 54);
    Place(m_finishInfo, 90, 114, 498, 28);
    Place(m_finishPath, 90, 146, 498, 84);
    Place(m_chkRun, 90, 238, 420, 24);
    Place(m_btnFinish, 488, 438, 100, 32);
}

void InstallerWindow::SetHeader(const std::wstring& title, const std::wstring& subtitle)
{
    m_titleText = title;
    m_subtitleText = subtitle;
    if (m_lblTitle)
        SetWindowTextW(m_lblTitle, m_titleText.c_str());
    if (m_lblSubtitle)
        SetWindowTextW(m_lblSubtitle, m_subtitleText.c_str());
}

void InstallerWindow::ShowMainControls(bool show)
{
    const int cmd = show ? SW_SHOW : SW_HIDE;
    for (HWND control : {m_lblPath, m_editPath, m_btnBrowse, m_lblPathHint, m_grpOptions, m_chkDesktop,
                         m_chkStart, m_chkAssoc, m_lblAssocHint, m_linkLicense, m_lblLanguage,
                         m_comboLanguage, m_lblStatus, m_btnInstall, m_btnCancel}) {
        ShowWindow(control, cmd);
    }
    if (show) {
        ShowWindow(m_progress, m_busy ? SW_SHOW : SW_HIDE);
        ShowWindow(m_btnDetails, m_showDetailsButton ? SW_SHOW : SW_HIDE);
    } else {
        ShowWindow(m_progress, SW_HIDE);
        ShowWindow(m_btnDetails, SW_HIDE);
    }
}

void InstallerWindow::ShowFinishControls(bool show)
{
    const int cmd = show ? SW_SHOW : SW_HIDE;
    for (HWND control : {m_finishGlyph, m_finishInfo, m_finishPath, m_chkRun, m_btnFinish})
        ShowWindow(control, cmd);
}

void InstallerWindow::ShowDetailsControls(bool show)
{
    const int cmd = show ? SW_SHOW : SW_HIDE;
    for (HWND control : {m_editDetail, m_btnDetailsBack})
        ShowWindow(control, cmd);
}

void InstallerWindow::UpdateDetailsButton()
{
    if (m_btnDetails)
        SetWindowTextW(m_btnDetails, Loc(L"查看详细信息", L"View details", L"Voir les détails"));
}

void InstallerWindow::EnterDetails()
{
    if (!m_showDetailsButton || m_detailsPage)
        return;
    m_detailsPage = true;
    ShowMainControls(false);
    ShowFinishControls(false);
    ShowDetailsControls(true);
    RefreshHeader();
    Layout();
    InvalidateRect(m_hwnd, nullptr, TRUE);
    const int length = GetWindowTextLengthW(m_editDetail);
    SendMessageW(m_editDetail, EM_SETSEL, static_cast<WPARAM>(length), static_cast<LPARAM>(length));
    SendMessageW(m_editDetail, EM_SCROLLCARET, 0, 0);
    SetFocus(m_btnDetailsBack);
}

void InstallerWindow::LeaveDetails()
{
    if (!m_detailsPage)
        return;
    m_detailsPage = false;
    ShowDetailsControls(false);
    if (m_finishPage) {
        ShowMainControls(false);
        ShowFinishControls(true);
        if (m_showDetailsButton)
            ShowWindow(m_btnDetails, SW_SHOW);
        SetDefaultButtonStyle(m_btnFinish, true);
        RefreshHeader();
        SetFocus(m_btnFinish);
    } else {
        ShowFinishControls(false);
        ShowMainControls(true);
        RefreshHeader();
        if (m_busy)
            SetFocus(m_hwnd);
        else
            SetFocus(m_btnInstall);
    }
    UpdateDetailsButton();
    Layout();
    InvalidateRect(m_hwnd, nullptr, TRUE);
}

void InstallerWindow::ClearDetail()
{
    m_detailContent.clear();
    if (m_editDetail)
        SetWindowTextW(m_editDetail, L"");
}

void InstallerWindow::AppendDetail(const std::wstring& text)
{
    if (text.empty() || !m_editDetail)
        return;
    const std::wstring stamp = Timestamp();
    m_detailContent += L"[" + stamp.substr(std::min<size_t>(11, stamp.size())) + L"]  " + text + L"\r\n";
    SetWindowTextW(m_editDetail, m_detailContent.c_str());
    const int length = GetWindowTextLengthW(m_editDetail);
    SendMessageW(m_editDetail, EM_SETSEL, static_cast<WPARAM>(length), static_cast<LPARAM>(length));
    SendMessageW(m_editDetail, EM_SCROLLCARET, 0, 0);
}

void InstallerWindow::SetStatus(const std::wstring& text, COLORREF color)
{
    m_statusColor = color;
    if (m_lblStatus) {
        SetWindowTextW(m_lblStatus, text.c_str());
        InvalidateRect(m_lblStatus, nullptr, TRUE);
    }
}

void InstallerWindow::SetProgress(int value)
{
    SendMessageW(m_progress, PBM_SETPOS, static_cast<WPARAM>(std::clamp(value, 0, 100)), 0);
}

void InstallerWindow::UpdateBusyStatus(int percent)
{
    m_currentPercent = percent;
    const wchar_t* text = nullptr;
    if (percent < 88)
        text = Loc(L"正在释放程序文件...", L"Extracting application files...",
                   L"Extraction des fichiers de l'application...");
    else if (percent < 94)
        text = Loc(L"正在准备安装目录...", L"Preparing the installation folder...",
                   L"Préparation du dossier d'installation...");
    else if (percent < 96)
        text = Loc(L"正在创建快捷方式...", L"Creating shortcuts...", L"Création des raccourcis...");
    else if (percent < 100)
        text = Loc(L"正在写入注册信息与文件关联...", L"Writing registry entries and file associations...",
                   L"Écriture des entrées de registre et associations de fichiers...");
    else
        text = Loc(L"安装完成。", L"Installation complete.", L"Installation terminée.");
    SetStatus(text, kColorText);
}

void InstallerWindow::SetBusy(bool busy)
{
    m_busy = busy;
    const BOOL enable = busy ? FALSE : TRUE;
    EnableWindow(m_editPath, enable && !m_start.upgrade);
    EnableWindow(m_btnBrowse, enable && !m_start.upgrade);
    EnableWindow(m_chkDesktop, enable);
    EnableWindow(m_chkStart, enable);
    EnableWindow(m_chkAssoc, enable);
    EnableWindow(m_btnInstall, enable);
    EnableWindow(m_btnCancel, enable);
    EnableWindow(m_linkLicense, enable);
    EnableWindow(m_comboLanguage, enable);
    if (busy) {
        m_currentPercent = 0;
        ShowWindow(m_progress, SW_SHOW);
        SetProgress(0);
        UpdateBusyStatus(0);
        SetFocus(m_hwnd);
    } else {
        ShowWindow(m_progress, SW_HIDE);
    }
}

void InstallerWindow::BrowseFolder()
{
    IFileOpenDialog* dialog = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IFileOpenDialog, reinterpret_cast<void**>(&dialog));
    if (FAILED(hr) || !dialog) {
        MessageBoxW(m_hwnd, (std::wstring(Loc(L"无法打开文件夹选择窗口：",
                                             L"Could not open the folder picker: ",
                                             L"Impossible d'ouvrir le sélecteur de dossier : ")) +
                             FormatHResult(hr)).c_str(),
                    Loc(L"安装 Vexo", L"Install Vexo", L"Installer Vexo"), MB_OK | MB_ICONERROR);
        return;
    }
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    dialog->SetTitle(Loc(L"选择 Vexo 安装文件夹", L"Choose the Vexo installation folder",
                         L"Choisir le dossier d'installation de Vexo"));

    std::wstring current = Trim(GetControlText(m_editPath));
    for (auto& ch : current) {
        if (ch == L'/')
            ch = L'\\';
    }
    std::wstring existing = current;
    while (!existing.empty() && !DirExists(existing)) {
        const size_t slash = existing.find_last_of(L'\\');
        if (slash == std::wstring::npos)
            break;
        existing = existing.substr(0, slash);
        while (existing.size() > 3 && existing.back() == L'\\')
            existing.pop_back();
        if (existing.size() <= 3)
            break;
    }
    if (DirExists(existing)) {
        IShellItem* folder = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(existing.c_str(), nullptr, IID_IShellItem,
                                                  reinterpret_cast<void**>(&folder))) && folder) {
            dialog->SetFolder(folder);
            folder->Release();
        }
    }

    if (SUCCEEDED(dialog->Show(m_hwnd))) {
        IShellItem* result = nullptr;
        if (SUCCEEDED(dialog->GetResult(&result)) && result) {
            PWSTR raw = nullptr;
            if (SUCCEEDED(result->GetDisplayName(SIGDN_FILESYSPATH, &raw)) && raw) {
                std::wstring chosen = raw;
                CoTaskMemFree(raw);
                std::wstring trimmedCurrent = current;
                while (trimmedCurrent.size() > 3 && trimmedCurrent.back() == L'\\')
                    trimmedCurrent.pop_back();
                const size_t slash = trimmedCurrent.find_last_of(L'\\');
                if (slash != std::wstring::npos) {
                    const std::wstring leaf = trimmedCurrent.substr(slash + 1);
                    const std::wstring parent = trimmedCurrent.substr(0, slash);
                    if (EqualsNoCase(leaf, kAppName) && SamePath(chosen, parent))
                        chosen = JoinPath(chosen, kAppName);
                }
                SetWindowTextW(m_editPath, chosen.c_str());
                if (m_statusColor == kColorError)
                    SetStatus(L"", kColorMuted);
            }
            result->Release();
        }
    }
    dialog->Release();
}

int AskInstallFailure(HWND owner, const wchar_t* error, bool optional)
{
    const TASKDIALOG_BUTTON buttons[] = {
        {IDRETRY, Loc(L"重试", L"Retry", L"Réessayer")},
        {IDCANCEL, Loc(L"取消安装", L"Cancel installation", L"Annuler")},
        {IDIGNORE, Loc(L"跳过此步骤", L"Skip this step", L"Ignorer cette étape")}
    };
    TASKDIALOGCONFIG config{};
    config.cbSize = sizeof(config);
    config.hwndParent = owner;
    config.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    config.pszWindowTitle = Loc(L"安装 Vexo", L"Install Vexo", L"Installer Vexo");
    config.pszMainIcon = TD_WARNING_ICON;
    config.pszMainInstruction = optional
        ? Loc(L"此步骤失败，可以跳过并继续安装。", L"This step failed. You can skip it and continue.",
              L"Cette étape a échoué. Vous pouvez continuer sans elle.")
        : Loc(L"安装需要完成此步骤。", L"This step is required to install Vexo.",
              L"Cette étape est nécessaire pour installer Vexo.");
    config.pszContent = error;
    config.cButtons = optional ? 3 : 2;
    config.pButtons = buttons;
    config.nDefaultButton = IDRETRY;
    int choice = IDCANCEL;
    if (FAILED(TaskDialogIndirect(&config, &choice, nullptr, nullptr)))
        return MessageBoxW(owner, error, config.pszWindowTitle, MB_RETRYCANCEL | MB_ICONWARNING);
    return choice;
}

void InstallerWindow::StartInstall()
{
    if (m_busy || m_finishPage || m_detailsPage)
        return;

    std::wstring normalized;
    std::wstring error;
    std::wstring rawPath = Trim(GetControlText(m_editPath));
    if (m_start.upgrade && !m_start.installDir.empty())
        rawPath = m_start.installDir;
    if (!NormalizeInstallPath(rawPath, normalized, error) ||
        !ValidateInstallDestination(normalized, error)) {
        SetStatus(Loc(L"安装位置无法使用。", L"Install location cannot be used.",
                      L"Dossier d'installation inutilisable."), kColorError);
        if (AskInstallFailure(m_hwnd, error.c_str(), false) != IDRETRY) {
            DestroyWindow(m_hwnd);
        } else if (m_start.upgrade) {
            PostMessageW(m_hwnd, WM_COMMAND, IDOK, 0);
        } else {
            SetFocus(m_editPath);
            SendMessageW(m_editPath, EM_SETSEL, 0, -1);
        }
        return;
    }

    std::vector<DWORD> running = FindRunningProcessesInDir(normalized);
    while (!running.empty()) {
        const int choice = MessageBoxW(
            m_hwnd,
            Loc(L"检测到 Vexo 正在运行。\n请保存工作并关闭 Vexo，然后点击“重试”继续。",
                L"Vexo is currently running.\nSave your work and close Vexo, then click Retry to continue.",
                L"Vexo est en cours d'exécution.\nEnregistrez votre travail et fermez Vexo, puis cliquez sur Réessayer pour continuer."),
            Loc(L"安装 Vexo", L"Install Vexo", L"Installer Vexo"), MB_RETRYCANCEL | MB_ICONWARNING);
        if (choice != IDRETRY) {
            DestroyWindow(m_hwnd);
            return;
        }
        running = FindRunningProcessesInDir(normalized);
    }

    m_installDir = normalized;
    SetWindowTextW(m_editPath, normalized.c_str());
    m_failed = false;
    m_detailsPage = false;
    ClearDetail();
    m_showDetailsButton = true;
    ShowWindow(m_btnDetails, SW_SHOW);
    UpdateDetailsButton();
    SetStatus(L"", kColorText);
    SetBusy(true);

    InstallOptions options;
    options.installDir = normalized;
    options.desktopShortcut = SendMessageW(m_chkDesktop, BM_GETCHECK, 0, 0) == BST_CHECKED;
    options.startMenuShortcut = SendMessageW(m_chkStart, BM_GETCHECK, 0, 0) == BST_CHECKED;
    options.fileAssociations = SendMessageW(m_chkAssoc, BM_GETCHECK, 0, 0) == BST_CHECKED;
    options.silent = false;
    options.logPath = m_start.logPath;
    if (!options.logPath.empty())
        LogInit(options.logPath);

    std::thread([this, options]() mutable {
        bool cancelled = false;
        options.onFailure = [&](const std::wstring& error, bool optional) {
            const int choice = static_cast<int>(SendMessageW(m_hwnd, kMsgInstallFailure, optional,
                                                             reinterpret_cast<LPARAM>(error.c_str())));
            cancelled = choice != IDRETRY && choice != IDIGNORE;
            return choice;
        };
        OpResult result = InstallVexo(options, [this](int percent, const std::wstring& detail) {
            auto* text = detail.empty() ? nullptr : new std::wstring(detail);
            PostMessageW(m_hwnd, kMsgProgress, static_cast<WPARAM>(percent), reinterpret_cast<LPARAM>(text));
        });
        auto* done = new WorkerResult{result.ok, result.pendingReboot, std::move(result.error), std::move(result.warning)};
        PostMessageW(m_hwnd, kMsgDone, cancelled, reinterpret_cast<LPARAM>(done));
    }).detach();
}

void InstallerWindow::EnterFinish(bool ok, const WorkerResult& result)
{
    SetBusy(false);
    m_detailsPage = false;
    ShowDetailsControls(false);
    if (!ok) {
        m_failed = true;
        ShowFinishControls(false);
        ShowMainControls(true);
        EnableWindow(m_btnBrowse, m_start.upgrade ? FALSE : TRUE);
        EnableWindow(m_editPath, m_start.upgrade ? FALSE : TRUE);
        RefreshHeader();
        SetStatus(Loc(L"安装失败。", L"Installation failed.", L"Échec de l'installation."), kColorError);
        const std::wstring message = result.error.empty()
                                         ? std::wstring(Loc(L"安装过程中发生未知错误。",
                                                            L"An unknown error occurred during installation.",
                                                            L"Une erreur inconnue s'est produite pendant l'installation."))
                                         : result.error;
        AppendDetail(std::wstring(Loc(L"安装失败：", L"Installation failed: ", L"Échec de l'installation : ")) + message);
        if (AskInstallFailure(m_hwnd, message.c_str(), false) == IDRETRY)
            PostMessageW(m_hwnd, WM_COMMAND, IDOK, 0);
        else
            DestroyWindow(m_hwnd);
        return;
    }

    m_failed = false;
    m_finishPage = true;
    ShowMainControls(false);
    ShowFinishControls(true);
    if (m_showDetailsButton)
        ShowWindow(m_btnDetails, SW_SHOW);
    RefreshHeader();
    SetDefaultButtonStyle(m_btnFinish, true);
    UpdateDetailsButton();
    Layout();
    InvalidateRect(m_hwnd, nullptr, TRUE);
    SetFocus(m_btnFinish);
    if (!result.warning.empty())
        MessageBoxW(m_hwnd, result.warning.c_str(), Loc(L"安装完成", L"Installation complete",
                    L"Installation terminée"), MB_OK | MB_ICONWARNING);
}

void InstallerWindow::FinishAndClose()
{
    if (m_finishPage && SendMessageW(m_chkRun, BM_GETCHECK, 0, 0) == BST_CHECKED) {
        const std::wstring exe = JoinPath(m_installDir, L"vexo.exe");
        while (!LaunchProcess(exe, L"", m_installDir)) {
            const auto message = std::wstring(Loc(L"安装已完成，但无法启动 Vexo。取消将关闭安装向导。\n",
                L"Vexo is installed but could not start. Cancel closes the installer.\n",
                L"Vexo est installé mais ne démarre pas. Annuler ferme l'assistant.\n")) + exe;
            if (MessageBoxW(m_hwnd, message.c_str(), L"Vexo", MB_RETRYCANCEL | MB_ICONWARNING) != IDRETRY)
                break;
        }
    }
    DestroyWindow(m_hwnd);
}

void InstallerWindow::OnDestroy()
{
    if (m_headerIcon) {
        DestroyIcon(m_headerIcon);
        m_headerIcon = nullptr;
    }
    DeleteFonts(m_fonts);
    if (m_bgBrush) {
        DeleteObject(m_bgBrush);
        m_bgBrush = nullptr;
    }
    if (m_accentBrush) {
        DeleteObject(m_accentBrush);
        m_accentBrush = nullptr;
    }
    if (m_lineBrush) {
        DeleteObject(m_lineBrush);
        m_lineBrush = nullptr;
    }
    PostQuitMessage(0);
}

void InstallerWindow::OnDpiChanged(UINT newDpi, const RECT* suggested)
{
    m_dpi = newDpi;
    if (suggested)
        SetWindowPos(m_hwnd, nullptr, suggested->left, suggested->top,
                     suggested->right - suggested->left, suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    RebuildFonts();
    RebuildHeaderIcon();
    ApplyLanguage();
    Layout();
    InvalidateRect(m_hwnd, nullptr, TRUE);
}

LRESULT InstallerWindow::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_CREATE:
        return OnCreate() ? 0 : -1;
    case WM_ERASEBKGND: {
        RECT rect{};
        GetClientRect(m_hwnd, &rect);
        FillRect(reinterpret_cast<HDC>(wParam), &rect, m_bgBrush);
        return 1;
    }
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(m_hwnd, &paint);
        RECT rect{};
        GetClientRect(m_hwnd, &rect);
        RECT bar{0, 0, rect.right, S(4)};
        FillRect(dc, &bar, m_accentBrush);
        RECT line{0, S(424), rect.right, S(425)};
        FillRect(dc, &line, m_lineBrush);
        EndPaint(m_hwnd, &paint);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = reinterpret_cast<HDC>(wParam);
        HWND control = reinterpret_cast<HWND>(lParam);
        COLORREF color = kColorText;
        if (control == m_lblSubtitle || control == m_lblPathHint || control == m_lblAssocHint ||
            control == m_finishPath || control == m_lblLanguage)
            color = kColorMuted;
        if (control == m_lblStatus)
            color = m_statusColor;
        if (control == m_finishGlyph)
            color = kColorAccent;
        SetTextColor(dc, color);
        SetBkColor(dc, kColorBg);
        return reinterpret_cast<LRESULT>(m_bgBrush);
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = reinterpret_cast<HDC>(wParam);
        SetTextColor(dc, IsWindowEnabled(m_editPath) ? kColorText : kColorMuted);
        SetBkColor(dc, kColorBg);
        return reinterpret_cast<LRESULT>(m_bgBrush);
    }
    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        const int code = HIWORD(wParam);
        if (id == 1008 && code == CBN_SELCHANGE) {
            if (!m_busy) {
                const int sel = static_cast<int>(SendMessageW(m_comboLanguage, CB_GETCURSEL, 0, 0));
                const UiLanguage next = sel == 0 ? UiLanguage::Chinese
                                                 : (sel == 2 ? UiLanguage::French : UiLanguage::English);
                if (next != GetLanguage()) {
                    SetLanguage(next);
                    ApplyLanguage();
                }
            }
            return 0;
        }
        if (code == BN_CLICKED) {
            if (id == IDOK) {
                if (m_detailsPage) {
                    LeaveDetails();
                } else if (!m_busy) {
                    if (m_finishPage)
                        FinishAndClose();
                    else
                        StartInstall();
                }
                return 0;
            }
            if (id == IDCANCEL) {
                if (m_detailsPage)
                    LeaveDetails();
                else if (!m_busy)
                    DestroyWindow(m_hwnd);
                return 0;
            }
            if (id == kIdBrowse) {
                if (!m_busy && !m_start.upgrade)
                    BrowseFolder();
                return 0;
            }
            if (id == kIdDetails) {
                EnterDetails();
                return 0;
            }
        }
        break;
    }
    case WM_NOTIFY: {
        const auto* header = reinterpret_cast<NMHDR*>(lParam);
        if (header && header->hwndFrom == m_linkLicense &&
            (header->code == NM_CLICK || header->code == NM_RETURN)) {
            OpenLicenseFile(m_hwnd);
            return 0;
        }
        break;
    }
    case kMsgInstallFailure:
        return AskInstallFailure(m_hwnd, reinterpret_cast<const wchar_t*>(lParam), wParam != 0);
    case kMsgProgress: {
        std::unique_ptr<std::wstring> detail(reinterpret_cast<std::wstring*>(lParam));
        if (detail && !detail->empty())
            AppendDetail(*detail);
        if (m_busy) {
            const int percent = static_cast<int>(static_cast<INT_PTR>(wParam));
            if (percent >= 0) {
                SetProgress(percent);
                UpdateBusyStatus(percent);
            }
        }
        return 0;
    }
    case kMsgDone: {
        std::unique_ptr<WorkerResult> result(reinterpret_cast<WorkerResult*>(lParam));
        if (!result || !m_busy)
            return 0;
        if (wParam) {
            SetBusy(false);
            DestroyWindow(m_hwnd);
            return 0;
        }
        const bool ok = result->ok;
        EnterFinish(ok, *result);
        return 0;
    }
    case WM_DPICHANGED:
        OnDpiChanged(HIWORD(wParam), reinterpret_cast<const RECT*>(lParam));
        return 0;
    case WM_CLOSE:
        if (!m_busy)
            DestroyWindow(m_hwnd);
        return 0;
    case WM_DESTROY:
        OnDestroy();
        return 0;
    default:
        break;
    }
    return DefWindowProcW(m_hwnd, message, wParam, lParam);
}

// ---------------------------------------------------------------------------
// Uninstaller window
// ---------------------------------------------------------------------------

class UninstallerWindow {
public:
    UninstallerWindow(HINSTANCE instance, const UninstallOptions& options)
        : m_instance(instance), m_options(options), m_installDir(options.installDir)
    {
    }

    int Run(bool* succeeded);

private:
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam);
    bool OnCreate();
    void OnDestroy();
    void OnDpiChanged(UINT newDpi, const RECT* suggested);

    int S(int value) const { return MulDiv(value, static_cast<int>(m_dpi), 96); }
    void Place(HWND control, int x, int y, int w, int h);
    HWND MakeStatic(const wchar_t* text, DWORD style, int id = 0);
    HWND MakeButton(const wchar_t* text, DWORD style, int id);
    void RebuildFonts();
    void ApplyAllFonts();
    void ApplyLanguage();
    void RefreshHeader();
    void RebuildHeaderIcon();
    void Layout();
    void SetStatus(const std::wstring& text, COLORREF color);
    void SetProgress(int value);
    void UpdateBusyStatus(int percent);
    void SetBusy(bool busy);
    void StartUninstall();
    void EnterFinish(bool ok, const WorkerResult& result);
    void ShowMainControls(bool show);
    void ShowFinishControls(bool show);
    void ShowDetailsControls(bool show);
    void EnterDetails();
    void LeaveDetails();
    void AppendDetail(const std::wstring& text);
    void ClearDetail();
    void UpdateDetailsButton();
    void CloseWithSelfDelete();

    HINSTANCE m_instance = nullptr;
    HWND m_hwnd = nullptr;
    UninstallOptions m_options;
    UINT m_dpi = 96;
    FontSet m_fonts;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_accentBrush = nullptr;
    HBRUSH m_lineBrush = nullptr;
    HICON m_headerIcon = nullptr;

    HWND m_lblTitle = nullptr;
    HWND m_lblSubtitle = nullptr;
    HWND m_icoHeader = nullptr;
    HWND m_lblInfo = nullptr;
    HWND m_lblPath = nullptr;
    HWND m_chkPurge = nullptr;
    HWND m_lblStatus = nullptr;
    HWND m_progress = nullptr;
    HWND m_btnUninstall = nullptr;
    HWND m_btnCancel = nullptr;
    HWND m_btnDetails = nullptr;

    HWND m_finishGlyph = nullptr;
    HWND m_finishInfo = nullptr;
    HWND m_finishNote = nullptr;
    HWND m_btnFinish = nullptr;

    HWND m_editDetail = nullptr;
    HWND m_btnDetailsBack = nullptr;

    std::wstring m_installDir;
    std::wstring m_detailContent;
    COLORREF m_statusColor = kColorMuted;
    int m_currentPercent = 0;
    bool m_busy = false;
    bool m_finishPage = false;
    bool m_detailsPage = false;
    bool m_failed = false;
    bool m_succeeded = false;
    bool m_showDetailsButton = false;
};

LRESULT CALLBACK UninstallerWindow::WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    UninstallerWindow* self = reinterpret_cast<UninstallerWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<UninstallerWindow*>(create->lpCreateParams);
        self->m_hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return TRUE;
    }
    if (!self)
        return DefWindowProcW(hwnd, message, wParam, lParam);
    const LRESULT result = self->HandleMessage(message, wParam, lParam);
    if (message == WM_NCDESTROY)
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
    return result;
}

int UninstallerWindow::Run(bool* succeeded)
{
    if (succeeded)
        *succeeded = false;
    if (!RegisterWindowClass(m_instance, kUninstallerClass, &UninstallerWindow::WindowProc))
        return 1;
    m_dpi = GetDpiForSystem();
    int x = 0, y = 0, width = 0, height = 0;
    SizeAndCenterWindow(520, 344, m_dpi, x, y, width, height);
    m_hwnd = CreateWindowExW(kWindowExStyle, kUninstallerClass, L"Vexo", kWindowStyle,
                             x, y, width, height, nullptr, nullptr, m_instance, this);
    if (!m_hwnd)
        return 1;
    ShowWindow(m_hwnd, SW_SHOW);
    UpdateWindow(m_hwnd);
    SetFocus(m_btnUninstall);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (m_hwnd && (message.hwnd == m_hwnd || IsChild(m_hwnd, message.hwnd)) &&
            IsDialogMessageW(m_hwnd, &message))
            continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (succeeded)
        *succeeded = m_succeeded;
    return 0;
}

HWND UninstallerWindow::MakeStatic(const wchar_t* text, DWORD style, int id)
{
    return CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_NOPREFIX | style,
                           0, 0, 0, 0, m_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                           m_instance, nullptr);
}

HWND UninstallerWindow::MakeButton(const wchar_t* text, DWORD style, int id)
{
    return CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style,
                           0, 0, 0, 0, m_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                           m_instance, nullptr);
}

bool UninstallerWindow::OnCreate()
{
    m_dpi = GetDpiForWindow(m_hwnd);
    if (m_dpi == 0)
        m_dpi = 96;
    m_bgBrush = CreateSolidBrush(kColorBg);
    m_accentBrush = CreateSolidBrush(kColorAccent);
    m_lineBrush = CreateSolidBrush(kColorLine);
    m_fonts = MakeFonts(m_dpi);
    if (!m_bgBrush || !m_accentBrush || !m_lineBrush)
        return false;

    m_lblTitle = MakeStatic(L"", SS_LEFT);
    m_lblSubtitle = MakeStatic(L"", SS_LEFT);
    m_icoHeader = MakeStatic(L"", SS_ICON | SS_CENTERIMAGE);
    m_lblInfo = MakeStatic(L"", SS_LEFT);
    m_lblPath = MakeStatic(L"", SS_LEFT);
    m_chkPurge = MakeButton(L"", BS_AUTOCHECKBOX, kIdPurgeData);
    m_lblStatus = MakeStatic(L"", SS_LEFT | SS_ENDELLIPSIS);
    m_progress = CreateWindowExW(0, PROGRESS_CLASSW, nullptr, WS_CHILD | PBS_SMOOTH,
                                 0, 0, 0, 0, m_hwnd, nullptr, m_instance, nullptr);
    m_btnUninstall = MakeButton(L"", BS_DEFPUSHBUTTON, IDOK);
    m_btnCancel = MakeButton(L"", BS_PUSHBUTTON, IDCANCEL);
    m_btnDetails = MakeButton(L"", BS_PUSHBUTTON, kIdDetails);

    m_finishGlyph = MakeStatic(L"✓", SS_LEFT);
    m_finishInfo = MakeStatic(L"", SS_LEFT);
    m_finishNote = MakeStatic(L"", SS_LEFT);
    m_btnFinish = MakeButton(L"", BS_PUSHBUTTON, IDOK);

    m_editDetail = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                   WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                   0, 0, 0, 0, m_hwnd, nullptr, m_instance, nullptr);
    m_btnDetailsBack = MakeButton(L"", BS_DEFPUSHBUTTON, IDCANCEL);

    if (!m_lblTitle || !m_lblSubtitle || !m_icoHeader || !m_lblInfo || !m_lblPath || !m_chkPurge ||
        !m_lblStatus || !m_progress || !m_btnUninstall || !m_btnCancel || !m_btnDetails ||
        !m_finishGlyph || !m_finishInfo || !m_finishNote || !m_btnFinish || !m_editDetail ||
        !m_btnDetailsBack) {
        return false;
    }
    SendMessageW(m_progress, PBM_SETRANGE32, 0, 100);
    SendMessageW(m_progress, PBM_SETPOS, 0, 0);
    SendMessageW(m_editDetail, EM_SETLIMITTEXT, 0x7FFFFFFE, 0);

    RebuildFonts();
    RebuildHeaderIcon();
    ApplyLanguage();
    ShowFinishControls(false);
    ShowDetailsControls(false);
    ShowMainControls(true);
    ShowWindow(m_progress, SW_HIDE);
    ShowWindow(m_btnDetails, SW_HIDE);
    Layout();
    return true;
}

void UninstallerWindow::RebuildFonts()
{
    FontSet next = MakeFonts(m_dpi);
    FontSet old = m_fonts;
    m_fonts = next;
    ApplyAllFonts();
    DeleteFonts(old);
}

void UninstallerWindow::ApplyAllFonts()
{
    ApplyFont(m_lblTitle, m_fonts.title);
    ApplyFont(m_lblSubtitle, m_fonts.subtitle);
    ApplyFont(m_lblInfo, m_fonts.info);
    ApplyFont(m_lblPath, m_fonts.smallText);
    ApplyFont(m_chkPurge, m_fonts.body);
    ApplyFont(m_lblStatus, m_fonts.smallText);
    ApplyFont(m_btnUninstall, m_fonts.button);
    ApplyFont(m_btnCancel, m_fonts.button);
    ApplyFont(m_btnDetails, m_fonts.button);
    ApplyFont(m_finishGlyph, m_fonts.glyph);
    ApplyFont(m_finishInfo, m_fonts.info);
    ApplyFont(m_finishNote, m_fonts.body);
    ApplyFont(m_btnFinish, m_fonts.button);
    ApplyFont(m_editDetail, m_fonts.body);
    ApplyFont(m_btnDetailsBack, m_fonts.button);
}

void UninstallerWindow::RefreshHeader()
{
    if (m_detailsPage) {
        SetWindowTextW(m_lblTitle, Loc(L"卸载详细信息", L"Uninstall details", L"Détails de la désinstallation"));
        SetWindowTextW(m_lblSubtitle,
                       (std::wstring(Loc(L"卸载过程记录", L"Uninstall log", L"Journal de désinstallation")) +
                        L" · Vexo " + kVersion).c_str());
        return;
    }
    if (m_finishPage) {
        SetWindowTextW(m_lblTitle, Loc(L"卸载完成", L"Uninstall complete", L"Désinstallation terminée"));
        SetWindowTextW(m_lblSubtitle, Loc(L"Vexo 已从计算机中移除。",
                                          L"Vexo has been removed from this computer.",
                                          L"Vexo a été supprimé de cet ordinateur."));
        return;
    }
    SetWindowTextW(m_lblTitle, Loc(L"卸载 Vexo", L"Uninstall Vexo", L"Désinstaller Vexo"));
    SetWindowTextW(m_lblSubtitle,
                   (std::wstring(Loc(L"版本 ", L"Version ", L"Version ")) + kVersion).c_str());
}

void UninstallerWindow::ApplyLanguage()
{
    SetWindowTextW(m_hwnd, Loc(L"Vexo 卸载程序", L"Vexo Uninstall", L"Désinstallation de Vexo"));
    SetWindowTextW(m_lblInfo, Loc(L"确定要卸载 Vexo 吗？", L"Do you want to uninstall Vexo?",
                                  L"Voulez-vous désinstaller Vexo ?"));
    SetWindowTextW(m_lblPath,
                   WrapText(std::wstring(Loc(L"安装位置：", L"Install location: ", L"Dossier d'installation : ")) +
                                m_installDir,
                            54).c_str());
    SetWindowTextW(m_chkPurge, Loc(L"同时删除个人设置、缓存和最近文件记录",
                                   L"Also delete personal settings, caches and recent-file history",
                                   L"Supprimer aussi les paramètres, caches et fichiers récents"));
    SetWindowTextW(m_btnUninstall, Loc(L"卸载", L"Uninstall", L"Désinstaller"));
    SetWindowTextW(m_btnCancel, Loc(L"取消", L"Cancel", L"Annuler"));
    SetWindowTextW(m_btnDetails, Loc(L"查看详细信息", L"View details", L"Voir les détails"));
    SetWindowTextW(m_btnDetailsBack, Loc(L"返回", L"Back", L"Retour"));
    SetWindowTextW(m_btnFinish, Loc(L"完成", L"Finish", L"Terminer"));
    SetWindowTextW(m_finishInfo, (L"Vexo " + std::wstring(kVersion) +
                                  Loc(L" 已卸载。", L" has been uninstalled.",
                                      L" a été désinstallé.")).c_str());
    RefreshHeader();
    if (m_failed)
        SetStatus(Loc(L"卸载失败。", L"Uninstall failed.", L"Échec de la désinstallation."), kColorError);
    else if (m_busy)
        UpdateBusyStatus(m_currentPercent);
    else
        SetStatus(L"", kColorMuted);
    InvalidateRect(m_hwnd, nullptr, TRUE);
}

void UninstallerWindow::RebuildHeaderIcon()
{
    if (m_headerIcon) {
        DestroyIcon(m_headerIcon);
        m_headerIcon = nullptr;
    }
    m_headerIcon = LoadScaledIcon(m_instance, S(62));
    if (m_icoHeader)
        SendMessageW(m_icoHeader, STM_SETICON, reinterpret_cast<WPARAM>(m_headerIcon), 0);
}

void UninstallerWindow::Place(HWND control, int x, int y, int w, int h)
{
    if (control)
        MoveWindow(control, S(x), S(y), S(w), S(h), TRUE);
}

void UninstallerWindow::Layout()
{
    Place(m_lblTitle, 32, 24, 372, 40);
    Place(m_lblSubtitle, 32, 64, 372, 22);
    Place(m_icoHeader, 422, 20, 64, 64);
    Place(m_editDetail, 32, 104, 456, 170);

    Place(m_lblInfo, 32, 104, 456, 26);
    Place(m_lblPath, 32, 132, 456, 72);
    Place(m_chkPurge, 32, 208, 456, 24);
    Place(m_lblStatus, 32, 236, 456, 20);
    Place(m_progress, 32, 260, 456, 12);
    Place(m_btnCancel, 292, 292, 88, 32);
    Place(m_btnUninstall, 388, 292, 100, 32);
    Place(m_btnDetails, 32, 292, 132, 32);
    Place(m_btnDetailsBack, 388, 292, 100, 32);

    Place(m_finishGlyph, 32, 108, 48, 54);
    Place(m_finishInfo, 90, 112, 400, 28);
    Place(m_finishNote, 90, 144, 400, 96);
    Place(m_btnFinish, 388, 292, 100, 32);
}

void UninstallerWindow::ShowMainControls(bool show)
{
    const int cmd = show ? SW_SHOW : SW_HIDE;
    for (HWND control : {m_lblInfo, m_lblPath, m_chkPurge, m_lblStatus, m_btnUninstall, m_btnCancel})
        ShowWindow(control, cmd);
    if (show) {
        ShowWindow(m_progress, m_busy ? SW_SHOW : SW_HIDE);
        ShowWindow(m_btnDetails, m_showDetailsButton ? SW_SHOW : SW_HIDE);
    } else {
        ShowWindow(m_progress, SW_HIDE);
        ShowWindow(m_btnDetails, SW_HIDE);
    }
}

void UninstallerWindow::ShowFinishControls(bool show)
{
    const int cmd = show ? SW_SHOW : SW_HIDE;
    for (HWND control : {m_finishGlyph, m_finishInfo, m_finishNote, m_btnFinish})
        ShowWindow(control, cmd);
}

void UninstallerWindow::ShowDetailsControls(bool show)
{
    const int cmd = show ? SW_SHOW : SW_HIDE;
    for (HWND control : {m_editDetail, m_btnDetailsBack})
        ShowWindow(control, cmd);
}

void UninstallerWindow::UpdateDetailsButton()
{
    if (m_btnDetails)
        SetWindowTextW(m_btnDetails, Loc(L"查看详细信息", L"View details", L"Voir les détails"));
}

void UninstallerWindow::EnterDetails()
{
    if (!m_showDetailsButton || m_detailsPage)
        return;
    m_detailsPage = true;
    ShowMainControls(false);
    ShowFinishControls(false);
    ShowDetailsControls(true);
    RefreshHeader();
    Layout();
    InvalidateRect(m_hwnd, nullptr, TRUE);
    const int length = GetWindowTextLengthW(m_editDetail);
    SendMessageW(m_editDetail, EM_SETSEL, static_cast<WPARAM>(length), static_cast<LPARAM>(length));
    SendMessageW(m_editDetail, EM_SCROLLCARET, 0, 0);
    SetFocus(m_btnDetailsBack);
}

void UninstallerWindow::LeaveDetails()
{
    if (!m_detailsPage)
        return;
    m_detailsPage = false;
    ShowDetailsControls(false);
    if (m_finishPage) {
        ShowMainControls(false);
        ShowFinishControls(true);
        if (m_showDetailsButton)
            ShowWindow(m_btnDetails, SW_SHOW);
        SetDefaultButtonStyle(m_btnFinish, true);
        RefreshHeader();
        SetFocus(m_btnFinish);
    } else {
        ShowFinishControls(false);
        ShowMainControls(true);
        RefreshHeader();
        if (m_busy)
            SetFocus(m_hwnd);
        else
            SetFocus(m_btnUninstall);
    }
    UpdateDetailsButton();
    Layout();
    InvalidateRect(m_hwnd, nullptr, TRUE);
}

void UninstallerWindow::ClearDetail()
{
    m_detailContent.clear();
    if (m_editDetail)
        SetWindowTextW(m_editDetail, L"");
}

void UninstallerWindow::AppendDetail(const std::wstring& text)
{
    if (text.empty() || !m_editDetail)
        return;
    const std::wstring stamp = Timestamp();
    m_detailContent += L"[" + stamp.substr(std::min<size_t>(11, stamp.size())) + L"]  " + text + L"\r\n";
    SetWindowTextW(m_editDetail, m_detailContent.c_str());
    const int length = GetWindowTextLengthW(m_editDetail);
    SendMessageW(m_editDetail, EM_SETSEL, static_cast<WPARAM>(length), static_cast<LPARAM>(length));
    SendMessageW(m_editDetail, EM_SCROLLCARET, 0, 0);
}

void UninstallerWindow::SetStatus(const std::wstring& text, COLORREF color)
{
    m_statusColor = color;
    if (m_lblStatus) {
        SetWindowTextW(m_lblStatus, text.c_str());
        InvalidateRect(m_lblStatus, nullptr, TRUE);
    }
}

void UninstallerWindow::SetProgress(int value)
{
    SendMessageW(m_progress, PBM_SETPOS, static_cast<WPARAM>(std::clamp(value, 0, 100)), 0);
}

void UninstallerWindow::UpdateBusyStatus(int percent)
{
    m_currentPercent = percent;
    const wchar_t* text = nullptr;
    if (percent < 74)
        text = Loc(L"正在移除程序文件...", L"Removing application files...",
                   L"Suppression des fichiers de l'application...");
    else if (percent < 92)
        text = Loc(L"正在清理快捷方式与注册信息...", L"Cleaning shortcuts and registry entries...",
                   L"Nettoyage des raccourcis et des entrées de registre...");
    else if (percent < 100)
        text = Loc(L"正在完成卸载...", L"Finishing uninstall...", L"Finalisation de la désinstallation...");
    else
        text = Loc(L"卸载完成。", L"Uninstall complete.", L"Désinstallation terminée.");
    SetStatus(text, kColorText);
}

void UninstallerWindow::SetBusy(bool busy)
{
    m_busy = busy;
    const BOOL enable = busy ? FALSE : TRUE;
    EnableWindow(m_chkPurge, enable);
    EnableWindow(m_btnUninstall, enable);
    EnableWindow(m_btnCancel, enable);
    if (busy) {
        m_currentPercent = 0;
        ShowWindow(m_progress, SW_SHOW);
        SetProgress(0);
        UpdateBusyStatus(0);
        SetFocus(m_hwnd);
    } else {
        ShowWindow(m_progress, SW_HIDE);
    }
}

void UninstallerWindow::StartUninstall()
{
    if (m_busy || m_finishPage || m_detailsPage)
        return;

    std::vector<DWORD> running = FindRunningProcessesInDir(m_installDir);
    if (!running.empty()) {
        const int choice = MessageBoxW(
            m_hwnd,
            Loc(L"检测到 Vexo 正在运行。\n是否关闭 Vexo 并继续卸载？",
                L"Vexo is currently running.\nClose Vexo and continue uninstalling?",
                L"Vexo est en cours d'exécution.\nFermer Vexo et poursuivre la désinstallation ?"),
            Loc(L"卸载 Vexo", L"Uninstall Vexo", L"Désinstaller Vexo"),
            MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON1);
        if (choice != IDYES)
            return;
        TerminateProcesses(running);
        running = FindRunningProcessesInDir(m_installDir);
        if (!running.empty()) {
            MessageBoxW(m_hwnd, Loc(L"无法关闭正在运行的 Vexo，请手动关闭后再卸载。",
                                    L"Could not close the running Vexo process. Close it manually and try again.",
                                    L"Impossible de fermer Vexo. Fermez-le manuellement puis réessayez."),
                        Loc(L"卸载 Vexo", L"Uninstall Vexo", L"Désinstaller Vexo"), MB_OK | MB_ICONERROR);
            return;
        }
    }

    m_failed = false;
    m_detailsPage = false;
    ClearDetail();
    m_showDetailsButton = true;
    ShowWindow(m_btnDetails, SW_SHOW);
    UpdateDetailsButton();
    SetBusy(true);
    UninstallOptions options = m_options;
    options.removeUserData = SendMessageW(m_chkPurge, BM_GETCHECK, 0, 0) == BST_CHECKED;
    options.silent = false;
    if (!options.logPath.empty())
        LogInit(options.logPath);

    std::thread([this, options]() {
        OpResult result = UninstallVexo(options, [this](int percent, const std::wstring& detail) {
            auto* text = detail.empty() ? nullptr : new std::wstring(detail);
            PostMessageW(m_hwnd, kMsgProgress, static_cast<WPARAM>(percent), reinterpret_cast<LPARAM>(text));
        });
        auto* done = new WorkerResult{result.ok, result.pendingReboot, std::move(result.error), std::move(result.warning)};
        PostMessageW(m_hwnd, kMsgDone, 0, reinterpret_cast<LPARAM>(done));
    }).detach();
}

void UninstallerWindow::EnterFinish(bool ok, const WorkerResult& result)
{
    SetBusy(false);
    m_detailsPage = false;
    ShowDetailsControls(false);
    if (!ok) {
        m_failed = true;
        ShowFinishControls(false);
        ShowMainControls(true);
        RefreshHeader();
        SetStatus(Loc(L"卸载失败。", L"Uninstall failed.", L"Échec de la désinstallation."), kColorError);
        const std::wstring message = result.error.empty()
                                         ? std::wstring(Loc(L"卸载过程中发生未知错误。",
                                                            L"An unknown error occurred during uninstall.",
                                                            L"Une erreur inconnue s'est produite pendant la désinstallation."))
                                         : result.error;
        AppendDetail(std::wstring(Loc(L"卸载失败：", L"Uninstall failed: ", L"Échec de la désinstallation : ")) + message);
        MessageBoxW(m_hwnd, message.c_str(), Loc(L"卸载 Vexo", L"Uninstall Vexo", L"Désinstaller Vexo"),
                    MB_OK | MB_ICONERROR);
        Layout();
        InvalidateRect(m_hwnd, nullptr, TRUE);
        return;
    }
    m_failed = false;
    m_succeeded = true;
    m_finishPage = true;
    ShowMainControls(false);
    ShowFinishControls(true);
    if (m_showDetailsButton)
        ShowWindow(m_btnDetails, SW_SHOW);
    RefreshHeader();
    SetWindowTextW(m_finishInfo, (L"Vexo " + std::wstring(kVersion) +
                                  Loc(L" 已卸载。", L" has been uninstalled.",
                                      L" a été désinstallé.")).c_str());

    std::wstring note;
    if (result.pendingReboot)
        note = Loc(L"部分被占用的文件将在系统重启后删除。",
                   L"Some in-use files will be removed after the next restart.",
                   L"Certains fichiers utilisés seront supprimés après le prochain redémarrage.");
    if (!result.warning.empty()) {
        if (!note.empty())
            note += L"\n";
        note += result.warning;
    }
    if (note.empty())
        note = Loc(L"感谢使用 Vexo。", L"Thank you for using Vexo.", L"Merci d'avoir utilisé Vexo.");
    SetWindowTextW(m_finishNote, WrapText(note, 44).c_str());
    SetDefaultButtonStyle(m_btnFinish, true);
    UpdateDetailsButton();
    Layout();
    InvalidateRect(m_hwnd, nullptr, TRUE);
    SetFocus(m_btnFinish);
}

void UninstallerWindow::CloseWithSelfDelete()
{
    DestroyWindow(m_hwnd);
}

void UninstallerWindow::OnDestroy()
{
    if (m_headerIcon) {
        DestroyIcon(m_headerIcon);
        m_headerIcon = nullptr;
    }
    DeleteFonts(m_fonts);
    if (m_bgBrush) {
        DeleteObject(m_bgBrush);
        m_bgBrush = nullptr;
    }
    if (m_accentBrush) {
        DeleteObject(m_accentBrush);
        m_accentBrush = nullptr;
    }
    if (m_lineBrush) {
        DeleteObject(m_lineBrush);
        m_lineBrush = nullptr;
    }
    PostQuitMessage(0);
}

void UninstallerWindow::OnDpiChanged(UINT newDpi, const RECT* suggested)
{
    m_dpi = newDpi;
    if (suggested)
        SetWindowPos(m_hwnd, nullptr, suggested->left, suggested->top,
                     suggested->right - suggested->left, suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    RebuildFonts();
    RebuildHeaderIcon();
    ApplyLanguage();
    Layout();
    InvalidateRect(m_hwnd, nullptr, TRUE);
}

LRESULT UninstallerWindow::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_CREATE:
        return OnCreate() ? 0 : -1;
    case WM_ERASEBKGND: {
        RECT rect{};
        GetClientRect(m_hwnd, &rect);
        FillRect(reinterpret_cast<HDC>(wParam), &rect, m_bgBrush);
        return 1;
    }
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(m_hwnd, &paint);
        RECT rect{};
        GetClientRect(m_hwnd, &rect);
        RECT bar{0, 0, rect.right, S(4)};
        FillRect(dc, &bar, m_accentBrush);
        RECT line{0, S(280), rect.right, S(281)};
        FillRect(dc, &line, m_lineBrush);
        EndPaint(m_hwnd, &paint);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = reinterpret_cast<HDC>(wParam);
        HWND control = reinterpret_cast<HWND>(lParam);
        COLORREF color = kColorText;
        if (control == m_lblSubtitle || control == m_lblPath || control == m_finishNote)
            color = kColorMuted;
        if (control == m_lblStatus)
            color = m_statusColor;
        if (control == m_finishGlyph)
            color = kColorAccent;
        SetTextColor(dc, color);
        SetBkColor(dc, kColorBg);
        return reinterpret_cast<LRESULT>(m_bgBrush);
    }
    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        const int code = HIWORD(wParam);
        if (code == BN_CLICKED) {
            if (id == IDOK) {
                if (m_detailsPage) {
                    LeaveDetails();
                } else if (!m_busy) {
                    if (m_finishPage)
                        CloseWithSelfDelete();
                    else
                        StartUninstall();
                }
                return 0;
            }
            if (id == IDCANCEL) {
                if (m_detailsPage)
                    LeaveDetails();
                else if (!m_busy)
                    CloseWithSelfDelete();
                return 0;
            }
            if (id == kIdDetails) {
                EnterDetails();
                return 0;
            }
        }
        break;
    }
    case kMsgProgress: {
        std::unique_ptr<std::wstring> detail(reinterpret_cast<std::wstring*>(lParam));
        if (detail && !detail->empty())
            AppendDetail(*detail);
        if (m_busy) {
            const int percent = static_cast<int>(static_cast<INT_PTR>(wParam));
            if (percent >= 0) {
                SetProgress(percent);
                UpdateBusyStatus(percent);
            }
        }
        return 0;
    }
    case kMsgDone: {
        std::unique_ptr<WorkerResult> result(reinterpret_cast<WorkerResult*>(lParam));
        if (!result || !m_busy)
            return 0;
        const bool ok = result->ok;
        EnterFinish(ok, *result);
        return 0;
    }
    case WM_DPICHANGED:
        OnDpiChanged(HIWORD(wParam), reinterpret_cast<const RECT*>(lParam));
        return 0;
    case WM_CLOSE:
        if (!m_busy)
            CloseWithSelfDelete();
        return 0;
    case WM_DESTROY:
        OnDestroy();
        return 0;
    default:
        break;
    }
    return DefWindowProcW(m_hwnd, message, wParam, lParam);
}

} // namespace

int RunInstallerWindow(HINSTANCE instance, const InstallerStartInfo& start)
{
    InstallerWindow window(instance, start);
    return window.Run();
}

int RunUninstallerWindow(HINSTANCE instance, const UninstallOptions& options, bool* succeeded)
{
    UninstallerWindow window(instance, options);
    return window.Run(succeeded);
}

} // namespace vexo
