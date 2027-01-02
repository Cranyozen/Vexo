// SPDX-License-Identifier: BSD-2-Clause
#include "windows_cache.h"
#include "windows_registration.h"

#include <algorithm>
#include <commctrl.h>
#include <thumbcache.h>
#include <wincodec.h>
#include <wrl.h>

namespace Vexo::Explorer {
using namespace Microsoft::WRL;

// Decode only a bounded PNG produced by Vexo. Neither Shell host loads Qt,
// OpenCascade, a model reader, or an image codec selected by the model file.
static HRESULT readBitmap(IStream* model, UINT edge, HBITMAP* result) try
{
    if (!model || !edge)
        return E_INVALIDARG;
    const auto path = cachePath(model, cacheDirectory(), true);
    if (path.empty())
        return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);

    ComPtr<IStream> png;
    HRESULT hr = SHCreateStreamOnFileEx(path.c_str(), STGM_READ | STGM_SHARE_DENY_WRITE,
                                       FILE_ATTRIBUTE_NORMAL, FALSE, nullptr, &png);
    if (FAILED(hr))
        return hr;
    STATSTG stat{};
    if (FAILED(png->Stat(&stat, STATFLAG_NONAME)) || stat.cbSize.QuadPart > 4 * 1024 * 1024)
        return WINCODEC_ERR_BADIMAGE;
    ComPtr<IWICBitmapDecoder> decoder;
    hr = CoCreateInstance(CLSID_WICPngDecoder, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&decoder));
    if (SUCCEEDED(hr))
        hr = decoder->Initialize(png.Get(), WICDecodeMetadataCacheOnDemand);
    ComPtr<IWICBitmapFrameDecode> frame;
    if (SUCCEEDED(hr))
        hr = decoder->GetFrame(0, &frame);
    UINT width = 0, height = 0;
    if (SUCCEEDED(hr))
        hr = frame->GetSize(&width, &height);
    if (FAILED(hr) || width != PreviewFormat::width || height != PreviewFormat::height)
        return WINCODEC_ERR_BADIMAGE;

    ComPtr<IWICBitmapSource> pixels;
    hr = WICConvertBitmapSource(GUID_WICPixelFormat32bppPBGRA, frame.Get(), &pixels);
    if (FAILED(hr))
        return hr;
    if (edge < width) {
        height = std::max(1u, (height * edge + width / 2) / width);
        width = edge;
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICBitmapScaler> scaler;
        hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                              IID_PPV_ARGS(&factory));
        if (SUCCEEDED(hr))
            hr = factory->CreateBitmapScaler(&scaler);
        if (SUCCEEDED(hr))
            hr = scaler->Initialize(pixels.Get(), width, height, WICBitmapInterpolationModeFant);
        if (FAILED(hr))
            return hr;
        pixels = scaler;
    }

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = LONG(width);
    info.bmiHeader.biHeight = -LONG(height);
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap)
        return E_OUTOFMEMORY;
    hr = pixels->CopyPixels(nullptr, 4 * width, 4 * width * height, static_cast<BYTE*>(bits));
    if (FAILED(hr))
        DeleteObject(bitmap);
    else
        *result = bitmap;
    return hr;
}
catch (...) {
    return E_FAIL;
}

template<typename... Interfaces>
class ModelStream : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IInitializeWithStream, Interfaces...> {
public:
    IFACEMETHODIMP Initialize(IStream* stream, DWORD) override
    {
        if (!stream)
            return E_POINTER;
        if (m_model)
            return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);
        m_model = stream;
        return S_OK;
    }
protected:
    ComPtr<IStream> m_model;
};

class DECLSPEC_UUID(VEXO_THUMBNAIL_GUID) ThumbnailProvider final : public ModelStream<IThumbnailProvider> {
public:
    IFACEMETHODIMP GetThumbnail(UINT edge, HBITMAP* bitmap, WTS_ALPHATYPE* alpha) override
    {
        if (!bitmap || !alpha)
            return E_POINTER;
        *bitmap = nullptr;
        *alpha = WTSAT_UNKNOWN;
        const auto hr = readBitmap(m_model.Get(), edge, bitmap);
        if (SUCCEEDED(hr))
            *alpha = WTSAT_ARGB;
        return hr;
    }
};
CoCreatableClass(ThumbnailProvider);

class DECLSPEC_UUID(VEXO_PREVIEW_GUID) PreviewHandler final :
        public ModelStream<IPreviewHandler, IOleWindow, IObjectWithSite, IPreviewHandlerVisuals> {
public:
    ~PreviewHandler() override { Unload(); }

    IFACEMETHODIMP SetWindow(HWND parent, const RECT* rect) override
    {
        if (!parent || !rect)
            return E_INVALIDARG;
        if (m_window && parent != m_parent)
            SetParent(m_window, parent);
        m_parent = parent;
        return SetRect(rect);
    }
    IFACEMETHODIMP SetRect(const RECT* rect) override
    {
        if (!rect)
            return E_POINTER;
        m_rect = *rect;
        if (m_window)
            MoveWindow(m_window, rect->left, rect->top, rect->right - rect->left,
                       rect->bottom - rect->top, TRUE);
        return S_OK;
    }
    IFACEMETHODIMP DoPreview() override
    {
        if (!m_parent || m_window)
            return E_UNEXPECTED;
        const HRESULT hr = readBitmap(m_model.Get(), PreviewFormat::width, &m_bitmap);
        m_model.Reset(); // Don't lock the selected file while the pane stays open.
        if (FAILED(hr))
            return hr;
        m_window = CreateWindowExW(0, L"STATIC", nullptr, WS_CHILD, 0, 0, 0, 0,
                                   m_parent, nullptr, nullptr, nullptr);
        if (!m_window || !SetWindowSubclass(m_window, windowProc, 1, DWORD_PTR(this))) {
            Unload();
            return E_FAIL;
        }
        SetRect(&m_rect);
        ShowWindow(m_window, SW_SHOWNOACTIVATE);
        return S_OK;
    }
    IFACEMETHODIMP Unload() override
    {
        if (m_window)
            DestroyWindow(m_window);
        m_window = nullptr;
        if (m_bitmap)
            DeleteObject(m_bitmap);
        m_bitmap = nullptr;
        m_model.Reset();
        return S_OK;
    }
    IFACEMETHODIMP SetFocus() override
    {
        if (!m_window)
            return E_FAIL;
        ::SetFocus(m_window);
        return S_OK;
    }
    IFACEMETHODIMP QueryFocus(HWND* focus) override
    {
        if (!focus)
            return E_POINTER;
        *focus = ::GetFocus();
        return S_OK;
    }
    IFACEMETHODIMP TranslateAccelerator(MSG* message) override
    {
        ComPtr<IPreviewHandlerFrame> frame;
        return m_site && SUCCEEDED(m_site.As(&frame)) ? frame->TranslateAccelerator(message) : S_FALSE;
    }
    IFACEMETHODIMP GetWindow(HWND* window) override
    {
        if (!window)
            return E_POINTER;
        *window = m_window;
        return m_window ? S_OK : E_FAIL;
    }
    IFACEMETHODIMP ContextSensitiveHelp(BOOL) override { return E_NOTIMPL; }
    IFACEMETHODIMP SetSite(IUnknown* site) override { m_site = site; return S_OK; }
    IFACEMETHODIMP GetSite(REFIID iid, void** site) override
    {
        return m_site ? m_site->QueryInterface(iid, site) : E_FAIL;
    }
    IFACEMETHODIMP SetBackgroundColor(COLORREF color) override
    {
        m_background = color;
        if (m_window)
            InvalidateRect(m_window, nullptr, FALSE);
        return S_OK;
    }
    IFACEMETHODIMP SetFont(const LOGFONTW*) override { return S_OK; }
    IFACEMETHODIMP SetTextColor(COLORREF) override { return S_OK; }

private:
    static LRESULT CALLBACK windowProc(HWND window, UINT msg, WPARAM wp, LPARAM lp,
                                       UINT_PTR id, DWORD_PTR data)
    {
        auto self = reinterpret_cast<PreviewHandler*>(data);
        if (msg == WM_NCDESTROY) {
            RemoveWindowSubclass(window, windowProc, id);
            self->m_window = nullptr;
        }
        if (msg == WM_ERASEBKGND)
            return 1;
        if (msg != WM_PAINT)
            return DefSubclassProc(window, msg, wp, lp);

        PAINTSTRUCT ps;
        HDC dc = BeginPaint(window, &ps);
        RECT rect;
        GetClientRect(window, &rect);
        SetDCBrushColor(dc, self->m_background);
        FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        constexpr int w = PreviewFormat::width, h = PreviewFormat::height;
        const double scale = std::min({1., double(rect.right) / w, double(rect.bottom) / h});
        const int width = int(w * scale), height = int(h * scale);
        if (HDC src = CreateCompatibleDC(dc)) {
            const auto old = SelectObject(src, self->m_bitmap);
            AlphaBlend(dc, (rect.right - width) / 2, (rect.bottom - height) / 2,
                       width, height, src, 0, 0, w, h, {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA});
            SelectObject(src, old);
            DeleteDC(src);
        }
        EndPaint(window, &ps);
        return 0;
    }

    ComPtr<IUnknown> m_site;
    HWND m_parent = nullptr;
    HWND m_window = nullptr;
    RECT m_rect{};
    HBITMAP m_bitmap = nullptr;
    COLORREF m_background = GetSysColor(COLOR_WINDOW);
};
CoCreatableClass(PreviewHandler);
} // namespace Vexo::Explorer

STDAPI DllGetClassObject(REFCLSID clsid, REFIID iid, void** object)
{
    return Microsoft::WRL::Module<Microsoft::WRL::InProc>::GetModule().GetClassObject(clsid, iid, object);
}

STDAPI DllCanUnloadNow()
{
    return Microsoft::WRL::Module<Microsoft::WRL::InProc>::GetModule().Terminate() ? S_OK : S_FALSE;
}
