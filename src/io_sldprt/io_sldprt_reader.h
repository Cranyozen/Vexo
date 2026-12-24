#pragma once
#include "../base/property_builtins.h"

#include "../base/io_reader.h"
#include "../base/io_single_format_factory.h"
#include <Poly_Triangulation.hxx>
#include <TopoDS_Shape.hxx>
#include <map>
#include <tuple>
#include <vector>

namespace Vexo::IO {

enum class SwTexture { None, Thread, Cast };

struct SwAppearance {
    int rgb = -1;
    float transparency = 0;
    float shininess = 0.3f;
    float specular = 0.2f;
    SwTexture texture = SwTexture::None;
    bool metal = false;
    bool operator<(const SwAppearance& b) const {
        return std::tie(rgb, transparency, shininess, specular, texture, metal)
             < std::tie(b.rgb, b.transparency, b.shininess, b.specular, b.texture, b.metal);
    }
};

class SldprtReader : public Reader {
public:
    explicit SldprtReader(bool assembly = false) : m_assembly(assembly) {}
    bool readFile(const FilePath&, TaskProgress*) override;
    TDF_LabelSequence transfer(DocumentPtr, TaskProgress*) override;
    void applyProperties(const PropertyGroup*) override {}
    static std::unique_ptr<PropertyGroup> createProperties(PropertyGroup*) { return {}; }

private:
    bool m_assembly;
    FilePath m_name;
    TopoDS_Shape m_solid;
    SwAppearance m_bodyStyle;
    struct Part {
        std::u16string path;
        std::map<SwAppearance, Handle(Poly_Triangulation)> meshes;
        bool hidden = false;
    };
    std::vector<Part> m_parts;
};

class SldprtFactoryReader : public SingleFormatFactoryReader<Format_SLDPRT, SldprtReader> {};
class SldasmReader : public SldprtReader {
public:
    SldasmReader() : SldprtReader(true) {}
};

class SldasmFactoryReader : public SingleFormatFactoryReader<Format_SLDASM, SldasmReader> {};

} // namespace Vexo::IO
