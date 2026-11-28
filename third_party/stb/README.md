# Vendored stb headers

Source: https://github.com/nothings/stb at commit
`6b5799bae8a1fe3792691ef4b72ae26434c3e799` (2026-11-19). The files are unmodified.

| File | Version | Used by |
|---|---|---|
| `stb_truetype.h` | v1.28 | library: font rasterization (`src/raster/text.c`) |
| `stb_image_write.h` | v1.19 | library: PNG output (`src/output/png.c`); tests |
| `stb_image.h` | v2.34 | tests and tools only (reading PNGs for image comparison) |

License: dual-licensed, MIT or public domain, at the user's choice. See
[LICENSE](LICENSE). ccplot uses them under the MIT alternative.

Inside the library, each implementation is compiled with `STBTT_STATIC` /
`STB_IMAGE_WRITE_STATIC`, so its symbols never clash with a copy of stb in the
user's own program.
