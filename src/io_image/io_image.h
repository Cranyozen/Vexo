/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "../base/io_writer.h"
#include "../base/application_item.h"
#include "../base/caf_utils.h"
#include "../base/tkernel_utils.h"
#include "../graphics/graphics_object_driver.h"

#include <gp_Dir.hxx>
#include <Image_AlienPixMap.hxx>
#include <Quantity_Color.hxx>
#include <TDF_Label.hxx>
#include <V3d_View.hxx>

#include <map>
#include <optional>
#include <vector>

// Pre-decls
namespace Vexo {
class GraphicsScene;
class GuiApplication;
class GuiDocument;
} // namespace Vexo

namespace Vexo::IO {

// Provides a writer for image creation
// Formats are those supported by OpenCascade with Image_AlienPixMap, see:
//     https://dev.opencascade.org/doc/refman/html/class_image___alien_pix_map.html#details
// The image format is specified with the extension for the target file path(eg .png, .jpeg, ...)
class ImageWriter : public Writer {
public:
    explicit ImageWriter(GuiApplication* guiApp);

    bool transfer(gsl::span<const ApplicationItem> appItems, TaskProgress* progress) override;
    bool writeFile(const FilePath& filepath, TaskProgress* progress) override;

    static std::unique_ptr<PropertyGroup> createProperties(
        PropertyGroup* parentGroup, const GuiApplication* guiApp = nullptr
    );
    void applyProperties(const PropertyGroup* params) override;

    // Parameters
    enum class CameraProjection {
        Perspective, Orthographic
    };

    enum class GradientFill {
        // No gadient fill, single color background specified with Parameters::backgroundColorStart
        None,
        // Gradient directed from left(colorStart) to right(colorEnd)
        Horizontal,
        // Gradient directed from top(colorStart) to bottom(colorEnd)
        Vertical,
        // Gradient directed from top-left corner(colorStart) to bottom-right(colorEnd)
        DiagonalTopLeftBottomRight,
        // Gradient directed from top-right corner(colorStart) to bottom-left(colorEnd)
        DiagonalTopRightBottomLeft,
        // Gradient directed from center(colorStart) in all directions forming concentric circles
        // towards colorEnd
        Radial
    };

    struct Parameters {
        Format previewFormat = Format_Unknown;
        int width = 128;
        int height = 128;
        Quantity_Color backgroundColorStart = Quantity_NOC_BLACK;
        Quantity_Color backgroundColorEnd = Quantity_NOC_BLACK;
        GradientFill backgroundGradientFill = GradientFill::None;
        gp_Vec cameraOrientation = gp_Vec{1, -1, 1}; // X+ Y- Z+
        CameraProjection cameraProjection = CameraProjection::Orthographic;
        // Renders over black and white, then recovers straight-alpha RGBA.
        bool transparentBackground = false;

        std::optional<Enumeration::Value> displayMode(const GraphicsObjectDriverPtr& driver) const;
        void setDisplayMode(const GraphicsObjectDriverPtr& driver, Enumeration::Value enumValue);

    private:
        std::map<GraphicsObjectDriverPtr, Enumeration::Value> m_driverDisplayModes;
        friend class ImageWriter;
    };

    Parameters& parameters() { return m_params; }
    const Parameters& constParameters() const { return m_params; }

    // Helper
    // Render the existing presentations without creating another scene.
    static OccHandle<Image_AlienPixMap> renderThumbnail(
            V3d_View& view, const Bnd_Box& bounds, Format format, int width, int height);
    static OccHandle<Image_AlienPixMap> createImage(GuiDocument* guiDoc, const Parameters& params);
    static OccHandle<Image_AlienPixMap> createImage(OccHandle<V3d_View> view);
    static OccHandle<V3d_View> createV3dView(GraphicsScene* gfxScene, const Parameters& params);

private:
    class Properties;
    GuiApplication* m_guiApp = nullptr;
    Parameters m_params;
    std::vector<ApplicationItem> m_vecAppItem;
};

class ImageFactoryWriter : public FactoryWriter {
public:
    explicit ImageFactoryWriter(GuiApplication* guiApp, Format previewFormat = Format_Unknown);
    gsl::span<const Format> formats() const override;
    std::unique_ptr<Writer> create(Format format) const override;
    std::unique_ptr<PropertyGroup> createProperties(Format format, PropertyGroup* parentGroup) const override;

private:
    GuiApplication* m_guiApp = nullptr;
    Format m_previewFormat;
};

} // namespace Vexo::IO
