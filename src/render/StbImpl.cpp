// Single translation unit that instantiates the stb libraries used by
// RasterBeat (image decode, PNG write, truetype rasterization).
//
// Keeping the implementations here means src/render, src/platform and src/ui
// can all include the stb headers without duplicate symbols. T4 must compile
// this file together with the other src/render/*.cpp sources.

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wtype-limits"
#endif

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_TRUETYPE_IMPLEMENTATION
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_PIC
#define STBI_NO_PNM

#include "stb_image.h"
#include "stb_image_write.h"
#include "stb_truetype.h"

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
