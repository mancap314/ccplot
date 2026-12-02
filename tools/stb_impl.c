/*
 * stb implementations for tools and tests only (never linked into libcyplot).
 * Compiled without cyplot's warning flags.
 */
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image.h"
#include "stb_image_write.h"
