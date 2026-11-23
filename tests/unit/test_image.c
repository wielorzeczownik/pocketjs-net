#include "image.h"

#include <gif_lib.h>
#include <png.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unity.h>
#include <webp/encode.h>
// jpeglib.h uses FILE without including stdio.h.
#include <jpeglib.h>

#define SOURCE_PATH TEST_DIRECTORY "/image.source"
#define TARGET_PATH TEST_DIRECTORY "/image.target"
#define PSM_5650 0
#define PSM_8888 3

static unsigned char
  target[IMAGE_HEADER_BYTES + (IMAGE_MAX_SIDE * IMAGE_MAX_SIDE * 4) + IMAGE_TRAILER_BYTES];
static long target_length;

void setUp(void) {
  remove(SOURCE_PATH);
  remove(TARGET_PATH);
}

void tearDown(void) {
}

static void write_bytes(const void *bytes, size_t length) {
  FILE *file = fopen(SOURCE_PATH, "wb");
  TEST_ASSERT_NOT_NULL(file);
  TEST_ASSERT_EQUAL_size_t(1, fwrite(bytes, length, 1, file));
  fclose(file);
}

static void write_png(const unsigned char *rgba, unsigned width, unsigned height, int interlace) {
  FILE *file = fopen(SOURCE_PATH, "wb");
  TEST_ASSERT_NOT_NULL(file);
  png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
  png_infop information = png_create_info_struct(png);
  png_init_io(png, file);
  png_set_IHDR(
    png,
    information,
    width,
    height,
    8,
    PNG_COLOR_TYPE_RGBA,
    interlace,
    PNG_COMPRESSION_TYPE_DEFAULT,
    PNG_FILTER_TYPE_DEFAULT
  );
  png_write_info(png, information);
  int passes = png_set_interlace_handling(png);
  for (int pass = 0; pass < passes; pass++) {
    for (unsigned row = 0; row < height; row++) {
      png_write_row(png, rgba + ((size_t)row * width * 4));
    }
  }
  png_write_end(png, information);
  png_destroy_write_struct(&png, &information);
  fclose(file);
}

static void write_solid_jpeg(unsigned width, unsigned height) {
  struct jpeg_compress_struct information;
  struct jpeg_error_mgr errors;
  FILE *file = fopen(SOURCE_PATH, "wb");
  TEST_ASSERT_NOT_NULL(file);
  information.err = jpeg_std_error(&errors);
  jpeg_create_compress(&information);
  jpeg_stdio_dest(&information, file);
  information.image_width = width;
  information.image_height = height;
  information.input_components = 3;
  information.in_color_space = JCS_RGB;
  jpeg_set_defaults(&information);
  jpeg_set_quality(&information, 95, TRUE);
  jpeg_start_compress(&information, TRUE);
  unsigned char *row = malloc((size_t)width * 3);
  for (unsigned column = 0; column < width; column++) {
    unsigned char *pixel = row + ((size_t)column * 3);
    pixel[0] = 255;
    pixel[1] = 0;
    pixel[2] = 0;
  }
  while (information.next_scanline < height) {
    JSAMPROW rows[1] = {row};
    jpeg_write_scanlines(&information, rows, 1);
  }
  jpeg_finish_compress(&information);
  jpeg_destroy_compress(&information);
  free(row);
  fclose(file);
}

static void write_gif(unsigned width, unsigned height, bool is_interlaced) {
  static const unsigned interlaced_starts[] = {0, 4, 2, 1};
  static const unsigned interlaced_steps[] = {8, 8, 4, 2};
  static const unsigned sequential_starts[] = {0};
  static const unsigned sequential_steps[] = {1};
  const unsigned *starts = is_interlaced ? interlaced_starts : sequential_starts;
  const unsigned *steps = is_interlaced ? interlaced_steps : sequential_steps;
  unsigned passes = is_interlaced ? 4 : 1;
  int error = 0;
  GifColorType colors[16];
  for (int index = 0; index < 16; index++) {
    colors[index].Red = colors[index].Green = colors[index].Blue = (GifByteType)(index * 16);
  }
  ColorMapObject *palette = GifMakeMapObject(16, colors);
  GifFileType *gif = EGifOpenFileName(SOURCE_PATH, false, &error);
  EGifSetGifVersion(gif, true);
  EGifPutScreenDesc(gif, (int)width, (int)height, 4, 0, palette);
  GraphicsControlBlock control = {.TransparentColor = 0, .DisposalMode = DISPOSAL_UNSPECIFIED};
  GifByteType extension[4];
  size_t length = EGifGCBToExtension(&control, extension);
  EGifPutExtension(gif, GRAPHICS_EXT_FUNC_CODE, (int)length, extension);
  EGifPutImageDesc(gif, 0, 0, (int)width, (int)height, is_interlaced, NULL);
  GifPixelType line[16];
  for (unsigned pass = 0; pass < passes; pass++) {
    for (unsigned row = starts[pass]; row < height; row += steps[pass]) {
      memset(line, (int)row, width);
      EGifPutLine(gif, line, (int)width);
    }
  }
  EGifCloseFile(gif, &error);
  GifFreeMapObject(palette);
}

static image_error convert(unsigned max_side, image_pixels pixels, image_size *size) {
  image_options options = {.max_side = max_side, .pixels = pixels};
  image_error error = image_convert(SOURCE_PATH, TARGET_PATH, &options, size);
  FILE *file = fopen(TARGET_PATH, "rb");
  target_length = file ? (long)fread(target, 1, sizeof target, file) : -1;
  if (file) {
    fclose(file);
  }
  return error;
}

static const unsigned char *
pixel(const image_size *size, unsigned row, unsigned column, unsigned bytes) {
  return target + IMAGE_HEADER_BYTES + ((size_t)row * size->texture_width * bytes) +
         ((size_t)column * bytes);
}

static void png_keeps_alpha_pixels_and_pads_the_texture(void) {
  const unsigned char rgba[] = {
    255, 0, 0, 255, 0, 255, 0, 128, 0, 0, 255, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12,
  };
  write_png(rgba, 3, 2, PNG_INTERLACE_NONE);
  image_size size;
  TEST_ASSERT_EQUAL(IMAGE_OK, convert(256, IMAGE_PIXELS_AUTOMATIC, &size));
  TEST_ASSERT_EQUAL_UINT(3, size.width);
  TEST_ASSERT_EQUAL_UINT(2, size.height);
  TEST_ASSERT_EQUAL_UINT(4, size.texture_width);
  TEST_ASSERT_EQUAL_UINT(2, size.texture_height);
  const unsigned char header[] = {4, 0, 2, 0, PSM_8888, 0, 0, 0};
  TEST_ASSERT_EQUAL_MEMORY(header, target, sizeof header);
  TEST_ASSERT_EQUAL_INT(IMAGE_HEADER_BYTES + (4 * 2 * 4) + IMAGE_TRAILER_BYTES, target_length);
  const unsigned char trailer[] = {3, 0, 2, 0};
  TEST_ASSERT_EQUAL_MEMORY(trailer, target + target_length - IMAGE_TRAILER_BYTES, sizeof trailer);
  TEST_ASSERT_EQUAL_MEMORY(rgba, pixel(&size, 0, 0, 4), 12);
  TEST_ASSERT_EQUAL_MEMORY(rgba + 12, pixel(&size, 1, 0, 4), 12);
  const unsigned char empty[4] = {0};
  TEST_ASSERT_EQUAL_MEMORY(empty, pixel(&size, 0, 3, 4), 4);
}

static void forced_5650_darkens_by_alpha(void) {
  const unsigned char rgba[] = {255, 255, 255, 255, 255, 255, 255, 0};
  write_png(rgba, 2, 1, PNG_INTERLACE_NONE);
  image_size size;
  TEST_ASSERT_EQUAL(IMAGE_OK, convert(256, IMAGE_PIXELS_5650, &size));
  TEST_ASSERT_EQUAL_UINT8(PSM_5650, target[4]);
  TEST_ASSERT_EQUAL_HEX8(0xFF, pixel(&size, 0, 0, 2)[0]);
  TEST_ASSERT_EQUAL_HEX8(0xFF, pixel(&size, 0, 0, 2)[1]);
  TEST_ASSERT_EQUAL_HEX8(0x00, pixel(&size, 0, 1, 2)[0]);
  TEST_ASSERT_EQUAL_HEX8(0x00, pixel(&size, 0, 1, 2)[1]);
}

static void jpeg_fits_the_longest_side(void) {
  write_solid_jpeg(1000, 500);
  image_size size;
  TEST_ASSERT_EQUAL(IMAGE_OK, convert(256, IMAGE_PIXELS_AUTOMATIC, &size));
  TEST_ASSERT_EQUAL_UINT(256, size.width);
  TEST_ASSERT_EQUAL_UINT(128, size.height);
  TEST_ASSERT_EQUAL_UINT(256, size.texture_width);
  TEST_ASSERT_EQUAL_UINT(128, size.texture_height);
  TEST_ASSERT_EQUAL_UINT8(PSM_5650, target[4]);
  const unsigned char *middle = pixel(&size, 64, 128, 2);
  unsigned value = middle[0] | ((unsigned)middle[1] << 8U);
  TEST_ASSERT_UINT_WITHIN(1, 31, value & 0x1FU);
  TEST_ASSERT_UINT_WITHIN(2, 0, (value >> 5U) & 0x3FU);
  TEST_ASSERT_UINT_WITHIN(1, 0, value >> 11U);
}

static void assert_gif_rows_land_in_place(bool is_interlaced) {
  write_gif(2, 10, is_interlaced);
  image_size size;
  TEST_ASSERT_EQUAL(IMAGE_OK, convert(256, IMAGE_PIXELS_AUTOMATIC, &size));
  TEST_ASSERT_EQUAL_UINT8(PSM_8888, target[4]);
  TEST_ASSERT_EQUAL_UINT(16, size.texture_height);
  TEST_ASSERT_EQUAL_UINT8(0, pixel(&size, 0, 0, 4)[3]);
  for (unsigned row = 1; row < 10; row++) {
    TEST_ASSERT_EQUAL_UINT8(row * 16, pixel(&size, row, 1, 4)[0]);
    TEST_ASSERT_EQUAL_UINT8(255, pixel(&size, row, 1, 4)[3]);
  }
}

static void interlaced_gif_rows_land_in_place(void) {
  assert_gif_rows_land_in_place(true);
}

static void sequential_gif_rows_land_in_place(void) {
  assert_gif_rows_land_in_place(false);
}

static void lossless_webp_keeps_pixels(void) {
  const unsigned char rgba[] = {10, 20, 30, 255, 40, 50, 60, 0, 70, 80, 90, 255, 1, 2, 3, 255};
  uint8_t *encoded = NULL;
  size_t length = WebPEncodeLosslessRGBA(rgba, 2, 2, 8, &encoded);
  TEST_ASSERT_GREATER_THAN(0, length);
  write_bytes(encoded, length);
  WebPFree(encoded);
  image_size size;
  TEST_ASSERT_EQUAL(IMAGE_OK, convert(256, IMAGE_PIXELS_AUTOMATIC, &size));
  TEST_ASSERT_EQUAL_UINT8(PSM_8888, target[4]);
  TEST_ASSERT_EQUAL_MEMORY(rgba, pixel(&size, 0, 0, 4), 4);
  TEST_ASSERT_EQUAL_MEMORY(rgba + 12, pixel(&size, 1, 1, 4), 4);
}

static void unknown_bytes_are_unsupported(void) {
  write_bytes("<html></html>", 13);
  image_size size;
  TEST_ASSERT_EQUAL(IMAGE_UNSUPPORTED, convert(256, IMAGE_PIXELS_AUTOMATIC, &size));
  TEST_ASSERT_EQUAL_INT(-1, target_length);
}

static void interlaced_png_is_unsupported(void) {
  const unsigned char rgba[16] = {0};
  write_png(rgba, 2, 2, PNG_INTERLACE_ADAM7);
  image_size size;
  TEST_ASSERT_EQUAL(IMAGE_UNSUPPORTED, convert(256, IMAGE_PIXELS_AUTOMATIC, &size));
}

static void truncated_png_is_invalid_and_leaves_no_file(void) {
  static unsigned char rgba[64 * 64 * 4];
  for (size_t index = 0; index < sizeof rgba; index++) {
    rgba[index] = (unsigned char)(index * 7U);
  }
  write_png(rgba, 64, 64, PNG_INTERLACE_NONE);
  FILE *file = fopen(SOURCE_PATH, "rb");
  TEST_ASSERT_NOT_NULL(file);
  static unsigned char bytes[sizeof rgba * 2];
  size_t length = fread(bytes, 1, sizeof bytes, file);
  fclose(file);
  write_bytes(bytes, length / 2);
  image_size size;
  TEST_ASSERT_EQUAL(IMAGE_INVALID, convert(256, IMAGE_PIXELS_AUTOMATIC, &size));
  TEST_ASSERT_EQUAL_INT(-1, target_length);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(png_keeps_alpha_pixels_and_pads_the_texture);
  RUN_TEST(forced_5650_darkens_by_alpha);
  RUN_TEST(jpeg_fits_the_longest_side);
  RUN_TEST(interlaced_gif_rows_land_in_place);
  RUN_TEST(sequential_gif_rows_land_in_place);
  RUN_TEST(lossless_webp_keeps_pixels);
  RUN_TEST(unknown_bytes_are_unsupported);
  RUN_TEST(interlaced_png_is_unsupported);
  RUN_TEST(truncated_png_is_invalid_and_leaves_no_file);
  return UNITY_END();
}
