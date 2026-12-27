/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "io_image.h"
#include "../base/bnd_utils.h"
#include <Graphic3d_CView.hxx>
#include <Graphic3d_LightSet.hxx>
#include <OpenGl_GraphicDriver.hxx>

#include "../base/application_item.h"
#include "../base/caf_utils.h"
#include "../base/cpp_utils.h"
#include "../base/document.h"
#include "../base/filepath_conv.h"
#include "../base/geom_utils.h"
#include "../base/io_system.h"
#include "../base/math_utils.h"
#include "../base/messenger.h"
#include "../base/occ_progress_indicator.h"
#include "../base/property_builtins.h"
#include "../base/property_enumeration.h"
#include "../base/task_progress.h"
#include "../base/tkernel_utils.h"
#include "../base/xcaf.h"
#include "../graphics/graphics_scene.h"
#include "../graphics/graphics_utils.h"
#include "../gui/gui_application.h"

#include <Aspect_Window.hxx>
#include <AIS_Shape.hxx>
#include <AIS_DisplayMode.hxx>
#include <V3d_AmbientLight.hxx>
#include <Graphic3d_GraphicDriver.hxx>
#include <Image_AlienPixMap.hxx>
#include <V3d_View.hxx>
#include <V3d_DirectionalLight.hxx>
#include <V3d_Viewer.hxx>

#include <fmt/format.h>
#include <gsl/util>
#include <algorithm>
#include <cmath>
#include <limits>

namespace Vexo {

namespace IO {

struct ImageWriterI18N {
    VEXO_DECLARE_TEXT_ID_FUNCTIONS(Vexo::IO::ImageWriterI18N)
};

class ImageWriter::Properties : public PropertyGroup {
public:
    Properties(PropertyGroup* parentGroup, const GuiApplication* guiApp)
        : PropertyGroup(parentGroup)
    {
        this->width.setDescription(ImageWriterI18N::textIdTr("Image width in pixels"));
        this->width.setConstraintsEnabled(true);
        this->width.setRange(0, std::numeric_limits<int>::max());

        this->height.setDescription(ImageWriterI18N::textIdTr("Image height in pixels"));
        this->height.setConstraintsEnabled(true);
        this->height.setRange(0, std::numeric_limits<int>::max());

        this->backgroundColorStart.setDescription(ImageWriterI18N::textIdTr(
            "Start color of the image background gradient"
        ));
        this->backgroundColorEnd.setDescription(ImageWriterI18N::textIdTr(
            "End color of the image background gradient"
        ));
        this->backgroundGradientFill.setDescription(ImageWriterI18N::textIdTr(
            "Type of gradient fill for the image background"
        ));
        this->transparentBackground.setDescription(ImageWriterI18N::textIdTr(
            "Render transparent RGBA output for PNG previews; background color settings are ignored"
        ));
        this->backgroundGradientFill.setDescriptions({
            { GradientFill::None, ImageWriterI18N::textIdTr("No gadient fill, single color background") },
            { GradientFill::Horizontal, ImageWriterI18N::textIdTr("Gradient directed from left to right") },
            { GradientFill::Vertical, ImageWriterI18N::textIdTr("Gradient directed from top to bottom") },
            { GradientFill::DiagonalTopLeftBottomRight, ImageWriterI18N::textIdTr("Gradient directed from top left corner to bottom right") },
            { GradientFill::DiagonalTopRightBottomLeft, ImageWriterI18N::textIdTr("Gradient directed from top right corner to bottom left") },
            { GradientFill::Radial, ImageWriterI18N::textIdTr("Gradient directed from center in all directions forming concentric circles") },
        });
        this->backgroundGradientFill.mutableEnumeration().changeTrContext(ImageWriterI18N::textIdContext());

        this->cameraOrientation.setDescription(ImageWriterI18N::textIdTr(
            "Camera orientation expressed in Z-up convention as a unit vector"
        ));
        this->cameraProjection.setDescription(ImageWriterI18N::textIdTr(
            "Camera projection type, specifies how the 3D scene is projected onto a 2D image for display"
        ));
        this->cameraProjection.mutableEnumeration().changeTrContext(ImageWriterI18N::textIdContext());

        if (guiApp) {
            // Create a PropertyEnumeration object for each graphics driver registered in the given
            // GuiApplication object
            // This PropertyEnumeration is mapped to the display modes specific to the driver
            m_textIdStringStorage.reserve(guiApp->graphicsObjectDrivers().size());
            for (const GraphicsObjectDriverPtr& driver : guiApp->graphicsObjectDrivers()) {
                if (driver->displayModes().empty())
                    continue; // Skip

                const std::string driverTypeName = driver->DynamicType()->Name();
                const std::string trDriverTypeName{GraphicsObjectDriverI18N::textIdTr(driverTypeName)};
                m_textIdStringStorage.push_back(fmt::format("{}_displayMode", driver->DynamicType()->Name()));
                auto propDisplayMode = std::make_unique<PropertyEnumeration>(
                    this, ImageWriterI18N::textId(m_textIdStringStorage.back()), &driver->displayModes()
                );
                auto msgDescription = ImageWriterI18N::textIdTr("Graphics display mode for the objects of type `{}`");
                propDisplayMode->setDescription(fmt::format(msgDescription, trDriverTypeName));
                this->mapDriverDisplayMode.insert({ driver, std::move(propDisplayMode) });
            }
        }
    }

    ~Properties()
    {
    }

    void restoreDefaults() override
    {
        const Parameters defaults;
        this->width.setValue(defaults.width);
        this->height.setValue(defaults.height);
        this->backgroundColorStart.setValue(defaults.backgroundColorStart);
        this->backgroundColorEnd.setValue(defaults.backgroundColorEnd);
        this->backgroundGradientFill.setValue(defaults.backgroundGradientFill);
        this->transparentBackground.setValue(defaults.transparentBackground);
        this->cameraOrientation.setValue(defaults.cameraOrientation);
        this->cameraProjection.setValue(defaults.cameraProjection);
        for (const auto& [driver, propDisplayMode] : this->mapDriverDisplayMode) {
            if (!driver->displayModes().empty())
                propDisplayMode->setValue(driver->defaultDisplayMode());
        }
    }

    PropertyInt width{ this, ImageWriterI18N::textId("width") };
    PropertyInt height{ this, ImageWriterI18N::textId("height") };
    PropertyOccColor backgroundColorStart{ this, ImageWriterI18N::textId("backgroundColorStart") };
    PropertyOccColor backgroundColorEnd{ this, ImageWriterI18N::textId("backgroundColorEnd") };
    PropertyEnum<GradientFill> backgroundGradientFill{ this, ImageWriterI18N::textId("backgroundGradientFill") };
    PropertyBool transparentBackground{ this, ImageWriterI18N::textId("transparentBackground") };
    PropertyOccVec cameraOrientation{ this, ImageWriterI18N::textId("cameraOrientation") };
    PropertyEnum<CameraProjection> cameraProjection{ this, ImageWriterI18N::textId("cameraProjection") };
    std::map<GraphicsObjectDriverPtr, std::unique_ptr<PropertyEnumeration>> mapDriverDisplayMode;

private:
    std::vector<std::string> m_textIdStringStorage;
};

namespace {

Aspect_GradientFillMethod toOccGradientFill(ImageWriter::GradientFill fill)
{
    switch (fill) {
    case ImageWriter::GradientFill::None:
        return Aspect_GFM_NONE;
    case ImageWriter::GradientFill::Horizontal:
        return Aspect_GFM_HOR;
    case ImageWriter::GradientFill::Vertical:
        return Aspect_GFM_VER;
    case ImageWriter::GradientFill::DiagonalTopLeftBottomRight:
        return Aspect_GFM_DIAG1;
    case ImageWriter::GradientFill::DiagonalTopRightBottomLeft:
        return Aspect_GFM_DIAG2;
    case ImageWriter::GradientFill::Radial:
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 6, 0)
        return Aspect_GradientFillMethod_Elliptical;
#else
        return Aspect_GFM_NONE;
#endif
    } // endswitch()

    return Aspect_GFM_NONE;
}

// Two renders over solid black and white determine coverage at every pixel,
// including antialiased edges and transparency:
//   black = alpha * foreground
//   white - black = (1 - alpha)
// The recovered foreground is straight-alpha RGBA, ready for a transparent PNG.
OccHandle<Image_AlienPixMap> recoverTransparentImage(
        const Image_PixMap& onBlack, const Image_PixMap& onWhite
    )
{
    if (onBlack.Width() != onWhite.Width() || onBlack.Height() != onWhite.Height())
        return {};

    auto result = makeOccHandle<Image_AlienPixMap>();
    if (!result->InitTrash(Image_Format_RGBA, onBlack.Width(), onBlack.Height()))
        return {};

    constexpr float transparentCutoff = 1.5f / 255.f;
    for (int y = 0; y < int(onBlack.Height()); ++y) {
        for (int x = 0; x < int(onBlack.Width()); ++x) {
            const Quantity_Color black = onBlack.PixelColor(x, y).GetRGB();
            const Quantity_Color white = onWhite.PixelColor(x, y).GetRGB();
            const float coverage =
                    (white.Red() - black.Red())
                    + (white.Green() - black.Green())
                    + (white.Blue() - black.Blue());
            float alpha = 1.f - coverage / 3.f;
            if (alpha <= transparentCutoff) {
                result->SetPixelColor(x, y, Quantity_ColorRGBA(0.f, 0.f, 0.f, 0.f));
                continue;
            }
            alpha = std::min(alpha, 1.f);
            if (alpha > 1.f - transparentCutoff)
                alpha = 1.f;
            const float inverse = 1.f / alpha;
            result->SetPixelColor(x, y, Quantity_ColorRGBA(
                std::clamp(float(black.Red()) * inverse, 0.f, 1.f),
                std::clamp(float(black.Green()) * inverse, 0.f, 1.f),
                std::clamp(float(black.Blue()) * inverse, 0.f, 1.f),
                alpha
            ));
        }
    }
    return result;
}

} // namespace

ImageWriter::ImageWriter(GuiApplication* guiApp)
    : m_guiApp(guiApp)
{
    for (const GraphicsObjectDriverPtr& driver : guiApp->graphicsObjectDrivers()) {
        if (!driver->displayModes().empty())
            m_params.m_driverDisplayModes.insert({ driver, driver->defaultDisplayMode() });
    }
}

bool ImageWriter::transfer(gsl::span<const ApplicationItem> appItems, TaskProgress* /*progress*/)
{
    m_vecAppItem.clear();
    System::visitUniqueItems(appItems, [&](const ApplicationItem& item) { m_vecAppItem.push_back(item); });
    if (m_vecAppItem.empty())
        this->messenger()->emitWarning(ImageWriterI18N::textIdTr("No transferred application items"));

    return true;
}

OccHandle<Image_AlienPixMap> ImageWriter::renderThumbnail(
        V3d_View& view, const Bnd_Box& bounds, Format format, int width, int height)
{
    if (width <= 0 || height <= 0 || !BndUtils::hasFinitePart(bounds))
        return {};

    const auto driver = OccHandle<OpenGl_GraphicDriver>::DownCast(view.Viewer()->Driver());
    if (!driver)
        return {};
    const bool opaque = driver->Options().buffersOpaqueAlpha;
    const auto camera = view.Camera();
    const auto lights = view.View()->Lights();
    const auto gradient = view.GradientBackground();
    const auto background = view.BackgroundColor();
    const auto params = view.RenderingParams();
    const bool immediate = view.SetImmediateUpdate(false);
    auto restore = gsl::finally([&] {
        driver->ChangeOptions().buffersOpaqueAlpha = opaque;
        view.SetCamera(camera);
        view.View()->SetLights(lights);
        view.ChangeRenderingParams() = params;
        Quantity_Color a, b;
        gradient.Colors(a, b);
        view.SetBackgroundColor(background);
        view.SetBgGradientColors(a, b, gradient.BgGradientFillMethod(), false);
        view.SetImmediateUpdate(immediate);
    });

    // Start with a clean camera so viewport pan, roll and zoom cannot leak in.
    // The model bounds exclude the origin trihedron and other viewer helpers.
    const bool sw = format == Format_SLDASM || format == Format_SLDPRT;
    auto preview = makeOccHandle<Graphic3d_Camera>();
    preview->SetProjectionType(Graphic3d_Camera::Projection_Orthographic);
    view.SetCamera(preview);
    if (format == Format_DXF) {
        view.SetProj(0, 0, 1);
        view.SetUp(0, 1, 0);
    }
    else if (sw) {
        view.SetProj(1, 0.85, 1);
        view.SetUp(0, 1, 0);
    }
    else {
        view.SetProj(1, -1, 1);
        view.SetUp(0, 0, 1);
    }
    preview->SetAspect(double(width) / height);
    view.FitAll(BndUtils::finitePart(bounds), 0.16, false);

    auto lighting = makeOccHandle<Graphic3d_LightSet>();
    auto fill = makeOccHandle<V3d_AmbientLight>();
    fill->SetIntensity(sw ? 0.95f : 0.65f);
    lighting->Add(fill);
    const gp_Dir direction = sw ? gp_Dir(-0.25, -1.0, -0.55) : gp_Dir(-0.35, 0.65, -1.0);
    auto key = makeOccHandle<V3d_DirectionalLight>(direction);
    key->SetIntensity(0.9f);
    lighting->Add(key);
    view.View()->SetLights(lighting);
    view.SetShadingModel(sw ? Graphic3d_TOSM_FRAGMENT : Graphic3d_TOSM_FACET);
    view.ChangeRenderingParams().IsAntialiasingEnabled = true;
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 6, 0)
    if (sw)
        view.ChangeRenderingParams().TransparencyMethod = Graphic3d_RTM_BLEND_OIT;
#endif
    // OCCT normally masks alpha writes for the window. Enable them only
    // for this offscreen dump, so large assemblies need just one pass.
    driver->ChangeOptions().buffersOpaqueAlpha = false;
    view.SetBgGradientStyle(Aspect_GFM_NONE, false);
    view.SetBackgroundColor(Quantity_NOC_BLACK);
    V3d_ImageDumpOptions options;
    options.Width = width;
    options.Height = height;
    options.BufferType = Graphic3d_BT_RGBA;
#if OCC_VERSION_HEX >= 0x070900
    options.TargetZLayerId = Graphic3d_ZLayerId_Default;
#endif
    auto pixels = makeOccHandle<Image_AlienPixMap>();
    if (!view.ToPixMap(*pixels, options))
        return {};
    if (pixels->Format() != Image_Format_RGBA && pixels->Format() != Image_Format_BGRA)
        return {};

    // Some window buffers return opaque alpha even for the clear color.
    // FitAll leaves a margin, so use the corner to detect this case.
    if (pixels->Row(0)[3] == 255) {
        view.SetBackgroundColor(Quantity_NOC_WHITE);
        Image_AlienPixMap white;
        if (!view.ToPixMap(white, options) || white.Format() != pixels->Format())
            return {};

        // The white and black renders differ by the uncovered fraction.
        // This preserves black geometry as well as partially covered edges.
        for (int y = 0; y < height; ++y) {
            auto* dst = pixels->ChangeRow(y);
            const auto* src = white.Row(y);
            for (int x = 0; x < width; ++x, dst += 4, src += 4) {
                const int delta = (src[0] - dst[0]) + (src[1] - dst[1]) + (src[2] - dst[2]);
                const int alpha = 255 - std::max(0, (delta + 1) / 3);
                dst[3] = alpha;
                if (alpha > 0 && alpha < 255) {
                    for (int c = 0; c < 3; ++c)
                        dst[c] = std::min(255, (dst[c] * 255 + alpha / 2) / alpha);
                }
            }
        }
    }
    return pixels;
}

bool ImageWriter::writeFile(const FilePath& filepath, TaskProgress* progress)
{
    if (GeomUtils::isNull(m_params.cameraOrientation))
        this->messenger()->emitError(ImageWriterI18N::textIdTr("Camera orientation vector must not be null"));

#if OCC_VERSION_HEX < OCC_VERSION_CHECK(7, 6, 0)
    if (m_params.backgroundGradientFill == GradientFill::Radial) {
        this->messenger()->emitWarning(ImageWriterI18N::textIdTr(
            "Background radial gradient fill is available since OpenCascade 7.6.\n"
            "Default to background single color"
        ));
    }
#endif

    // Create 3D view
#ifdef VEXO_USE_EGL
    // GUI exports have no QOpenGLWidget to supply a current EGL context.
    GraphicsScene gfxScene(graphicsCreateHeadlessDriver());
#else
    GraphicsScene gfxScene;
#endif
    const bool thumbnail = m_params.previewFormat != Format_Unknown;
    const bool blackBackground = !thumbnail && !m_params.transparentBackground
            && m_params.backgroundGradientFill == GradientFill::None
            && m_params.backgroundColorStart.IsEqual(Quantity_NOC_BLACK);
    Bnd_Box bounds;
    OccHandle<V3d_View> view = ImageWriter::createV3dView(&gfxScene, m_params);
    std::vector<std::pair<GraphicsObjectPtr, TDF_Label>> previewShapes;
    auto fnMapGraphicsObject = [&](const TDF_Label& labelEntity) {
        auto driver = m_guiApp->findCompatibleGraphicsObjectDriver(labelEntity);
        if (driver) {
            auto gfxObject = driver->createObject(labelEntity);
            gfxScene.addObject(gfxObject);
            if ((blackBackground || m_params.previewFormat == Format_GLTF) && XCaf::isShape(labelEntity))
                previewShapes.emplace_back(gfxObject, labelEntity);
            auto itDisplayMode = m_params.m_driverDisplayModes.find(driver);
            if (itDisplayMode != m_params.m_driverDisplayModes.cend())
                driver->applyDisplayMode(gfxObject, itDisplayMode->second);
            if (thumbnail)
                bounds.Add(GraphicsUtils::AisObject_boundingBox(gfxObject));
        }
    };

    const int itemCount = static_cast<int>(m_vecAppItem.size());
    // Render application items
    for (const ApplicationItem& appItem : m_vecAppItem) {
        if (appItem.isDocument()) {
            // Iterate other root entities
            const DocumentPtr doc = appItem.document();
            for (TreeNodeId nodeId : doc->allEntityNodeIds()) {
                const TDF_Label labelEntity = doc->modelTreeNodeLabel(nodeId);
                if (m_params.previewFormat == Format_SLDASM && XCaf::isShapeAssembly(labelEntity)) {
                    // SW occurrence meshes are already in world coordinates. Render
                    // visible leaves individually, as in GuiDocument::mapEntity.
                    const auto& tree = doc->modelTree();
                    const auto colors = doc->xcaf().colorTool();
                    traverseTree(nodeId, tree, [&](TreeNodeId id) {
                        if (tree.nodeIsLeaf(id) && colors->IsVisible(tree.nodeData(tree.nodeParent(id))))
                            fnMapGraphicsObject(tree.nodeData(id));
                    });
                }
                else {
                    fnMapGraphicsObject(labelEntity);
                }
            }
        }
        else if (appItem.isDocumentTreeNode()) {
            const TDF_Label labelNode = appItem.documentTreeNode().label();
            fnMapGraphicsObject(labelNode);
        }

        const auto itemProgress = Cpp::indexInSpan(m_vecAppItem, appItem);
        progress->setValue(MathUtils::toPercent(itemProgress, 0, itemCount));
    }

    if (!thumbnail) {
        view->Redraw();
        GraphicsUtils::V3dView_fitAll(view);
    }
    auto renderPreview = [&]() -> OccHandle<Image_AlienPixMap> {
        if (thumbnail)
            return renderThumbnail(*view, bounds, m_params.previewFormat, m_params.width, m_params.height);
        if (!m_params.transparentBackground)
            return ImageWriter::createImage(view);

        view->SetBackgroundColor(Quantity_Color(0.0, 0.0, 0.0, Quantity_TOC_sRGB));
        view->Redraw();
        const auto onBlack = ImageWriter::createImage(view);
        if (!onBlack)
            return {};
        view->SetBackgroundColor(Quantity_Color(1.0, 1.0, 1.0, Quantity_TOC_sRGB));
        view->Redraw();
        const auto onWhite = ImageWriter::createImage(view);
        if (!onWhite)
            return {};
        return recoverTransparentImage(*onBlack, *onWhite);
    };
    OccHandle<Image_AlienPixMap> pixmap = renderPreview();
    if (!pixmap)
        return false;

    // A missing texture decoder can leave only a black silhouette on the dark card.
    // Retry with the same shapes and camera, bypassing the material in this preview only.
    if (!previewShapes.empty()) {
        // Preserve intentional dark colors in exports. Only retry an entirely black image.
        const double threshold = thumbnail ? 0.2 : 0.;
        const int step = thumbnail ? 3 : 1;
        bool lit = false;
        for (int y = 0; !lit && y < int(pixmap->Height()); y += step) {
            for (int x = 0; x < int(pixmap->Width()); x += step) {
                const auto rgb = pixmap->PixelColor(x, y).GetRGB();
                if (rgb.Red() > threshold || rgb.Green() > threshold || rgb.Blue() > threshold) {
                    lit = true;
                    break;
                }
            }
        }
        if (!lit) {
            for (const auto& entry : previewShapes) {
                gfxScene.eraseObject(entry.first);
                auto neutral = makeOccHandle<AIS_Shape>(XCaf::shape(entry.second));
                neutral->SetDisplayMode(AIS_Shaded);
                neutral->SetColor(Quantity_NOC_GRAY80);
                gfxScene.addObject(neutral);
            }
            auto retry = renderPreview();
            if (retry)
                pixmap = retry;
        }
    }

    const bool okSave = pixmap->Save(filepathTo<TCollection_AsciiString>(filepath));
    return okSave;
}

std::unique_ptr<PropertyGroup> ImageWriter::createProperties(
        PropertyGroup* parentGroup, const GuiApplication* guiApp
    )
{
    return std::make_unique<Properties>(parentGroup, guiApp);
}

void ImageWriter::applyProperties(const PropertyGroup* params)
{
    auto ptr = dynamic_cast<const Properties*>(params);
    if (ptr) {
        m_params.width = ptr->width;
        m_params.height = ptr->height;
        m_params.backgroundColorStart = ptr->backgroundColorStart;
        m_params.backgroundColorEnd = ptr->backgroundColorEnd;
        m_params.backgroundGradientFill = ptr->backgroundGradientFill;
        m_params.transparentBackground = ptr->transparentBackground;
        m_params.cameraOrientation = ptr->cameraOrientation;
        m_params.cameraProjection = ptr->cameraProjection;

        m_params.m_driverDisplayModes.clear();
        for (const auto& [driver, propDisplayMode] : ptr->mapDriverDisplayMode)
            m_params.m_driverDisplayModes.insert({ driver, propDisplayMode->value()});
    }
}

OccHandle<Image_AlienPixMap> ImageWriter::createImage(GuiDocument* guiDoc, const Parameters& params)
{
    if (!guiDoc)
        return {};

    const GuiDocument::ViewTrihedronMode onEntryTrihedronMode = guiDoc->viewTrihedronMode();
    const bool onEntryOriginTrihedronVisible = guiDoc->isOriginTrihedronVisible();
    OccHandle<V3d_View> view = ImageWriter::createV3dView(guiDoc->graphicsScene(), params);

    auto _ = gsl::finally([=]{
        guiDoc->graphicsScene()->v3dViewer()->SetViewOff(view);
        guiDoc->setViewTrihedronMode(onEntryTrihedronMode);
        if (guiDoc->isOriginTrihedronVisible() != onEntryOriginTrihedronVisible)
            guiDoc->toggleOriginTrihedronVisibility();
    });

    guiDoc->graphicsScene()->clearSelection();
    guiDoc->setViewTrihedronMode(GuiDocument::ViewTrihedronMode::None);
    if (guiDoc->isOriginTrihedronVisible())
        guiDoc->toggleOriginTrihedronVisibility();

    GraphicsUtils::V3dView_fitAll(view);
    return ImageWriter::createImage(view);
}

OccHandle<Image_AlienPixMap> ImageWriter::createImage(OccHandle<V3d_View> view)
{
    auto pixmap = makeOccHandle<Image_AlienPixMap>();
    V3d_ImageDumpOptions dumpOptions;
    dumpOptions.BufferType = Graphic3d_BT_RGB;
    view->Window()->Size(dumpOptions.Width, dumpOptions.Height);
    const bool okPixmap = view->ToPixMap(*pixmap.get(), dumpOptions);
    if (!okPixmap)
        return {};

#ifndef OCCT_STATIC_BUILD
    // The compact Windows build uses WIC, which needs the native BGR layout.
    pixmap->SetFormat(Image_Format_RGB);
#endif
    return pixmap;
}

OccHandle<V3d_View> ImageWriter::createV3dView(GraphicsScene* gfxScene, const Parameters& params)
{
    auto fnToGfxCamProjection = [](ImageWriter::CameraProjection proj) {
        switch (proj) {
        case CameraProjection::Orthographic: return Graphic3d_Camera::Projection_Orthographic;
        case CameraProjection::Perspective:  return Graphic3d_Camera::Projection_Perspective;
        default: return Graphic3d_Camera::Projection_Orthographic;
        }
    };

    // Create 3D view
    OccHandle<V3d_View> view = gfxScene->createV3dView();
    view->ChangeRenderingParams().IsAntialiasingEnabled = true;
    view->ChangeRenderingParams().NbMsaaSamples = 4;
    if (params.backgroundGradientFill == GradientFill::None) {
        view->SetBackgroundColor(params.backgroundColorStart);
    }
    else {
        view->SetBgGradientColors(
            params.backgroundColorStart,
            params.backgroundColorEnd,
            toOccGradientFill(params.backgroundGradientFill),
            false/*!ToUpdate*/
        );
    }

    view->Camera()->SetProjectionType(fnToGfxCamProjection(params.cameraProjection));
    if (!GeomUtils::isNull(params.cameraOrientation))
        view->SetProj(params.cameraOrientation.X(), params.cameraOrientation.Y(), params.cameraOrientation.Z());
    else
        view->SetProj(1, -1, 1);

    // Create virtual window
    auto wnd = graphicsCreateVirtualWindow(view->Viewer()->Driver(), params.width, params.height);
    view->SetWindow(wnd);

    return view;
}

std::optional<Enumeration::Value>
ImageWriter::Parameters::displayMode(const GraphicsObjectDriverPtr& driver) const
{
    auto it = m_driverDisplayModes.find(driver);
    if (it != m_driverDisplayModes.cend())
        return it->second;

    return std::nullopt;
}

void ImageWriter::Parameters::setDisplayMode(const GraphicsObjectDriverPtr& driver, Enumeration::Value enumValue)
{
    auto it = m_driverDisplayModes.find(driver);
    if (it != m_driverDisplayModes.end())
        it->second = enumValue;
}


ImageFactoryWriter::ImageFactoryWriter(GuiApplication* guiApp, Format previewFormat)
    : m_guiApp(guiApp), m_previewFormat(previewFormat)
{
}

gsl::span<const Format> ImageFactoryWriter::formats() const
{
    static const Format arrayFormat[] = { Format_Image };
    return arrayFormat;
}

std::unique_ptr<Writer> ImageFactoryWriter::create(Format format) const
{
    if (format == Format_Image) {
        auto writer = std::make_unique<ImageWriter>(m_guiApp);
        writer->parameters().previewFormat = m_previewFormat;
        return writer;
    }

    return {};
}

std::unique_ptr<PropertyGroup> ImageFactoryWriter::createProperties(Format format, PropertyGroup* parentGroup) const
{
    if (format == Format_Image)
        return ImageWriter::createProperties(parentGroup, m_guiApp);

    return {};
}

} // namespace IO
} // namespace Vexo
