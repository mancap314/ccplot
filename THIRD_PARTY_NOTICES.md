# Third-party notices

ccplot is MIT-licensed (see [LICENSE](LICENSE)). It bundles the following
third-party components:

| Component | Location | License |
|---|---|---|
| stb (`stb_truetype.h`, `stb_image_write.h`, `stb_image.h`) by Sean Barrett | [third_party/stb/](third_party/stb/) | MIT or public domain ([text](third_party/stb/LICENSE)) |

## Data

| Data | Location | Source |
|---|---|---|
| Colour names and sRGB values (657 entries, matching R's `colors()`) | [src/raster/color_names.c](src/raster/color_names.c) | X11 `rgb.txt` colour definitions, as tabulated in R's grDevices. Names and values only; no R code is included. |
| HCL to sRGB conversion constants (D65 white point, sRGB matrix and gamma) | [src/raster/color.c](src/raster/color.c) | Published colorimetry (CIE-LUV, sRGB / IEC 61966-2-1), arranged as in R's `hcl()` so results match R exactly. |
