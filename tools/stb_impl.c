/*
 * stb implementations for tools and tests only (never linked into libccplot).
 * Compiled without ccplot's warning flags.
 */
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image.h"
#include "stb_image_write.h"
