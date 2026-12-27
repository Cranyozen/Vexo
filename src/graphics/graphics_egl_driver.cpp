// SPDX-License-Identifier: BSD-2-Clause

#ifdef VEXO_USE_EGL

#include "graphics_utils.h"

#include <Aspect_GraphicDeviceDefinitionError.hxx>
#include <OpenGl_GraphicDriver.hxx>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <vector>

namespace Vexo {
namespace {

// Image export and thumbnail workers run without QGuiApplication. Use a
// separate EGL display so they never consult DISPLAY or disturb Qt's display.
class HeadlessDisplay {
public:
    HeadlessDisplay()
    {
        if (initialize(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY))
            return;

        // Some non-Mesa drivers only expose headless rendering by EGLDevice.
        const auto queryDevices = reinterpret_cast<PFNEGLQUERYDEVICESEXTPROC>(
                eglGetProcAddress("eglQueryDevicesEXT"));
        EGLint count = 0;
        if (queryDevices && queryDevices(0, nullptr, &count) && count > 0) {
            std::vector<EGLDeviceEXT> devices(count);
            if (queryDevices(count, devices.data(), &count)) {
                for (int i = 0; i < count; ++i) {
                    if (initialize(EGL_PLATFORM_DEVICE_EXT, devices[i]))
                        return;
                }
            }
        }
        throw Aspect_GraphicDeviceDefinitionError("Failed to initialize headless EGL");
    }

    ~HeadlessDisplay() { eglTerminate(display); }

    EGLDisplay display = EGL_NO_DISPLAY;

private:
    bool initialize(EGLenum platform, void* nativeDisplay)
    {
        display = eglGetPlatformDisplay(platform, nativeDisplay, nullptr);
        return display != EGL_NO_DISPLAY && eglInitialize(display, nullptr, nullptr);
    }
};

class HeadlessDriver final : public OpenGl_GraphicDriver {
public:
    HeadlessDriver() : OpenGl_GraphicDriver(nullptr, false)
    {
        initHeadlessContext();
        ChangeOptions().buffersNoSwap = true;
        ChangeOptions().useSystemBuffer = false;
    }

    ~HeadlessDriver() override
    {
        if (myEglContext != EGL_NO_CONTEXT) {
            const auto context = myEglContext;
            const auto display = myEglDisplay;
            ReleaseContext();
            if (eglGetCurrentContext() == context)
                eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            eglDestroyContext(display, context);
        }
    }

private:
    void initHeadlessContext()
    {
        static HeadlessDisplay connection;
        const EGLDisplay display = connection.display;
        const EGLint attributes[] = {
            EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
            EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 8, EGL_NONE
        };
        EGLConfig config = nullptr;
        EGLint count = 0;
        if (!eglBindAPI(EGL_OPENGL_API)
                || !eglChooseConfig(display, attributes, &config, 1, &count) || !count)
            throw Aspect_GraphicDeviceDefinitionError("No EGL OpenGL pbuffer configuration");

        const EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, nullptr);
        if (!context || !InitEglContext(display, context, config)) {
            if (context)
                eglDestroyContext(display, context);
            throw Aspect_GraphicDeviceDefinitionError("Failed to create the offscreen EGL context");
        }
    }
};

} // namespace

OccHandle<Graphic3d_GraphicDriver> graphicsCreateHeadlessDriver()
{
    return new HeadlessDriver;
}

} // namespace Vexo

#endif
