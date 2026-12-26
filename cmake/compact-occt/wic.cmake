# Apply narrow changes to a build-tree copy of the OCCT 7.9 WIC backend.
# Both Save overloads use the same indexed-pixel conversion.
set(original "${OCCT_SOURCE}/src/Image/Image_AlienPixMap.cxx")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
file(READ "${original}" wic)
function(wic_replace before after)
    string(FIND "${wic}" "${before}" pos)
    if(pos EQUAL -1)
        message(FATAL_ERROR "Incompatible OCCT WIC backend: missing ${before}")
    endif()
    string(REPLACE "${before}" "${after}" result "${wic}")
    set(wic "${result}" PARENT_SCOPE)
endfunction()

configure_file(tga.hxx tga.hxx COPYONLY)
wic_replace("#include <fstream>" "#include <fstream>\n#include \"tga.hxx\"")
wic_replace("Clear();\n\n  Image_ComPtr<IWICImagingFactory>" [=[Clear();
  TCollection_AsciiString lower(theFileName);
  lower.LowerCase();
  if (lower.EndsWith(".tga"))
    return loadTga(*this, theFileName, theData, theLength);

  Image_ComPtr<IWICImagingFactory>]=])

# Rendered RGB frames have no input palette. Quantize once and use the
# same palette for both conversion and encoding, without mutating the image.
wic_replace("static bool convertData(" "static bool convertData(Image_ComPtr<IWICPalette>& palette, ")
wic_replace("|| theWicImgFactory.CreateFormatConverter" [=[|| theWicImgFactory.CreatePalette(&palette.ChangePtr()) != S_OK
      || palette->InitializeFromBitmap(anSrcImg.get(), 256, FALSE) != S_OK
      || theWicImgFactory.CreateFormatConverter]=])
wic_replace("theSrcPixMapData.GetPalette()" "palette.get()")
wic_replace("Image_PixMapData  aConvertedData;" "Image_PixMapData  aConvertedData;\n  Image_ComPtr<IWICPalette> palette;")
wic_replace("convertData(*this, aWicPixelFormat, *aWicImgFactory, aConvertedData);" [=[if (!convertData(palette, *this, aWicPixelFormat, *aWicImgFactory, aConvertedData))
      return false;
    aConvertedData.SetTopDown(IsTopDown());]=])
wic_replace("myPalette == NULL || aWicFrameEncode->SetPalette(myPalette)" "palette.IsNull() || aWicFrameEncode->SetPalette(palette.get())")
set(patched "${CMAKE_CURRENT_BINARY_DIR}/Image_AlienPixMap.cxx")
file(GENERATE OUTPUT "${patched}" CONTENT "${wic}")
list(REMOVE_ITEM sources "${original}")
list(APPEND sources "${patched}")
set_source_files_properties("${patched}" PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
