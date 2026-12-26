"""Generate smaller, bit-exact OCCT 7.9 lookup tables in the build tree."""
from pathlib import Path
import math
import re
import struct
import sys


def array(kind, name, values):
    lines = [", ".join(map(str, values[i:i+12])) for i in range(0, len(values), 12)]
    return f"static const {kind} {name}[] = {{\n" + ",\n".join(lines) + "\n};\n"


def bits(value):
    return struct.unpack("<Q", struct.pack("<d", value))[0]


def bernstein(src):
    text = (src / "AppCont/AppCont_ContMatrices_4.cxx").read_text()
    head, body = text.split("static const Standard_Real VBMatrix[] = {")
    data, function = body.split("};", 1)
    values = [float(x) for x in data.split(",")]
    # The order-2 matrices contain the two linear basis functions. Reuse
    # them at every degree, preserving OCCT's decimal rounding in signed ULPs.
    nodes = values[:600]
    delta = []
    for order in range(2, 27):
        for points in range(1, 25):
            start = points * (points - 1)
            for i in range(order):
                for j in range(points):
                    x, y = 1., 1.
                    for _ in range(order - 1 - i):
                        x *= nodes[start + j]
                    for _ in range(i):
                        y *= nodes[start + points + j]
                    estimate = (x * y) * math.comb(order - 1, i)
                    correction = bits(values[len(delta)]) - bits(estimate)
                    if not -32768 <= correction <= 32767:
                        raise ValueError("Unsupported Bernstein table")
                    delta.append(correction)
    if len(delta) != len(values):
        raise ValueError("Unexpected Bernstein table length")
    signature, _ = function.split("  //  math_Matrix VB(")
    return (head + "#include <cstdint>\n#include <cstring>\n"
            + array("double", "nodes", [x.hex() for x in nodes])
            + array("short", "correction", delta)
            + "#pragma float_control(precise, on, push)\n"
            + signature + """
  if (nbpoints <= 0 || classe <= 0)
    return;
  if (classe < 2)
    throw Standard_DimensionError("VBernstein: classe < 2");
  const int start = nbpoints * (nbpoints - 1);
  const int offset = 300 * ((classe - 1) * classe / 2 - 1) + classe * start / 2;
  for (int j = 0; j < nbpoints; ++j)
  {
    double x[26] = {1.}, y[26] = {1.};
    for (int i = 1; i < classe; ++i)
    {
      x[i] = x[i - 1] * nodes[start + j];
      y[i] = y[i - 1] * nodes[start + nbpoints + j];
    }
    int choose = 1;
    for (int i = 0; i < classe; ++i)
    {
      double value = (x[classe - 1 - i] * y[i]) * choose;
      std::uint64_t bits;
      std::memcpy(&bits, &value, sizeof(bits));
      bits += correction[offset + i * nbpoints + j];
      std::memcpy(&value, &bits, sizeof(value));
      M(i + 1, j + 1) = value;
      choose = choose * (classe - 1 - i) / (i + 1);
    }
  }
}
#pragma float_control(pop)
""")


def unicode_tables(src):
    folder = src / "Resource"
    text = (folder / "Resource_ConvertUnicode.c").read_text()
    # Intern repeated 32-entry pages, including the all-zero page.
    pages = {}
    tables = ""
    for file, names in [("Shiftjis", ("sjisuni", "unisjis")), ("GB2312", ("gbuni", "unigb"))]:
        source = (folder / f"Resource_{file}.pxx").read_text()
        text = text.replace(f'#include "Resource_{file}.pxx"', "")
        for name in names:
            body = source.split(name + "[65536] = {")[1].split("};")[0]
            values = [int(x, 0) for x in body.strip().rstrip(",").split(",")]
            if len(values) != 65536:
                raise ValueError(name)
            index = [pages.setdefault(tuple(values[i:i+32]), len(pages))
                     for i in range(0, len(values), 32)]
            tables += array("char16", name, index)
            text, count = re.subn(rf"\b{name}\s*\[(\w+)\]",
                                  rf"pages[{name}[\1 >> 5] * 32 + (\1 & 31)]", text)
            if count != 1:
                raise ValueError("Unsupported lookup: " + name)
    tables += array("char16", "pages", [value for page in pages for value in page])
    marker = "typedef unsigned short char16 ;"
    return text.replace(marker, marker + "\n" + tables)


if __name__ == "__main__":
    src, out = map(Path, sys.argv[1:])
    (out / "CompactBernstein.cxx").write_text(bernstein(src))
    (out / "CompactUnicode.c").write_text(unicode_tables(src))
