# Third-party notices

ccplot is MIT-licensed (see [LICENSE](LICENSE)). It bundles the following
third-party components:

| Component | Location | License |
|---|---|---|
| stb (`stb_truetype.h`, `stb_image_write.h`, `stb_image.h`) by Sean Barrett | [third_party/stb/](third_party/stb/) | MIT or public domain ([text](third_party/stb/LICENSE)) |
| Liberation Sans 2.1.5 (Regular, Bold, Italic, Bold Italic), © Google / Red Hat | [assets/fonts/](assets/fonts/) (embedded into libccplot) | SIL Open Font License 1.1 ([text](assets/fonts/LICENSE)) |

## Data

| Data | Location | Source |
|---|---|---|
| Colour names and sRGB values (657 entries, matching R's `colors()`) | [src/raster/color_names.c](src/raster/color_names.c) | X11 `rgb.txt` colour definitions, as tabulated in R's grDevices. Names and values only; no R code is included. |
| HCL to sRGB conversion constants (D65 white point, sRGB matrix and gamma) | [src/raster/color.c](src/raster/color.c) | Independent implementation of the standard CIE-LUV → XYZ → sRGB formulas, using the same numeric constants as R's `hcl()` so 8-bit results match R exactly. |
