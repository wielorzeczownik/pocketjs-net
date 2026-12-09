#include "image.h"

#include <gif_lib.h>
#include <png.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <webp/decode.h>
#include <webp/demux.h>
// jpeglib.h uses FILE without including stdio.h.
#include <jpeglib.h>

#define SIGNATURE_BYTES 12
#define WEBP_FORMAT_OFFSET 8
#define RGBA_BYTES 4
#define RGB565_BYTES 2
#define LOW_BYTE_MASK 0xFFU
#define BITS_PER_BYTE 8U
#define HEADER_WIDTH_OFFSET 0
#define HEADER_HEIGHT_OFFSET 2
#define HEADER_PIXELS_OFFSET 4
#define TRAILER_HEIGHT_OFFSET 2
#define FIVE_BIT_DROP 3U
#define SIX_BIT_DROP 2U
#define RGB565_GREEN_SHIFT 5U
#define RGB565_BLUE_SHIFT 11U
#define JPEG_SCALE_DENOMINATOR 8
#define FULLY_OPAQUE 0xFF
#define GRAPHICS_CONTROL_BYTES 4

typedef struct {
  FILE *target;
  image_pixels pixels;
  unsigned source_width;
  unsigned source_height;
  image_size size;
  unsigned bytes_per_pixel;
  unsigned rows_written;
  unsigned char *texture;
} writer;

static unsigned power_of_two_at_least(unsigned value) {
  unsigned result = 1;
  while (result < value) {
    result <<= 1U;
  }
  return result;
}

static void
fit(unsigned width, unsigned height, unsigned max_side, unsigned *out_width, unsigned *out_height) {
  unsigned longest = width > height ? width : height;
  if (longest <= max_side) {
    *out_width = width;
    *out_height = height;
    return;
  }
  *out_width = (unsigned)((uint64_t)width * max_side / longest);
  *out_height = (unsigned)((uint64_t)height * max_side / longest);
  *out_width = *out_width ? *out_width : 1;
  *out_height = *out_height ? *out_height : 1;
}

static unsigned nearest(unsigned index, unsigned target_length, unsigned source_length) {
  return (unsigned)((((uint64_t)index * 2) + 1) * source_length / ((uint64_t)target_length * 2));
}

static int is_too_large(unsigned width, unsigned height) {
  return width == 0 || height == 0 || width > IMAGE_MAX_SOURCE_SIDE ||
         height > IMAGE_MAX_SOURCE_SIDE;
}

static void store_little_endian_16(unsigned char *target, unsigned value) {
  target[0] = (unsigned char)(value & LOW_BYTE_MASK);
  target[1] = (unsigned char)((value >> BITS_PER_BYTE) & LOW_BYTE_MASK);
}

static size_t row_bytes(const writer *output) {
  return (size_t)output->size.texture_width * output->bytes_per_pixel;
}

static image_error
writer_begin(writer *output, unsigned width, unsigned height, int has_alpha, unsigned max_side) {
  if (is_too_large(width, height)) {
    return IMAGE_UNSUPPORTED;
  }
  image_pixels pixels = output->pixels;
  if (pixels == IMAGE_PIXELS_AUTOMATIC) {
    pixels = has_alpha ? IMAGE_PIXELS_8888 : IMAGE_PIXELS_5650;
  }
  output->pixels = pixels;
  output->bytes_per_pixel = pixels == IMAGE_PIXELS_8888 ? RGBA_BYTES : RGB565_BYTES;
  output->source_width = width;
  output->source_height = height;
  fit(width, height, max_side, &output->size.width, &output->size.height);
  output->size.texture_width = power_of_two_at_least(output->size.width);
  output->size.texture_height = power_of_two_at_least(output->size.height);
  // Every small write or seek on the Memory Stick costs milliseconds, so the texture is built in
  // memory and written once.
  output->texture = calloc(output->size.texture_height, row_bytes(output));
  return output->texture ? IMAGE_OK : IMAGE_NO_MEMORY;
}

static image_error writer_finish(const writer *output) {
  unsigned char header[IMAGE_HEADER_BYTES] = {0};
  store_little_endian_16(header + HEADER_WIDTH_OFFSET, output->size.texture_width);
  store_little_endian_16(header + HEADER_HEIGHT_OFFSET, output->size.texture_height);
  header[HEADER_PIXELS_OFFSET] = (unsigned char)output->pixels;
  unsigned char trailer[IMAGE_TRAILER_BYTES];
  store_little_endian_16(trailer, output->size.width);
  store_little_endian_16(trailer + TRAILER_HEIGHT_OFFSET, output->size.height);
  size_t texture_bytes = (size_t)output->size.texture_height * row_bytes(output);
  if (
    fwrite(header, sizeof header, 1, output->target) != 1 ||
    fwrite(output->texture, texture_bytes, 1, output->target) != 1 ||
    fwrite(trailer, sizeof trailer, 1, output->target) != 1
  ) {
    return IMAGE_STORAGE;
  }
  return IMAGE_OK;
}

static void
store_pixel(const writer *output, unsigned char *row, unsigned column, const unsigned char *rgba) {
  unsigned char *pixel = row + ((size_t)column * output->bytes_per_pixel);
  if (output->pixels == IMAGE_PIXELS_8888) {
    memcpy(pixel, rgba, RGBA_BYTES);
    return;
  }
  unsigned alpha = rgba[3];
  unsigned red = rgba[0] * alpha / FULLY_OPAQUE;
  unsigned green = rgba[1] * alpha / FULLY_OPAQUE;
  unsigned blue = rgba[2] * alpha / FULLY_OPAQUE;
  unsigned value = ((blue >> FIVE_BIT_DROP) << RGB565_BLUE_SHIFT) |
                   ((green >> SIX_BIT_DROP) << RGB565_GREEN_SHIFT) | (red >> FIVE_BIT_DROP);
  store_little_endian_16(pixel, value);
}

static void writer_put_row(writer *output, unsigned source_row, const unsigned char *rgba) {
  const unsigned char *built = NULL;
  for (unsigned target_row = 0; target_row < output->size.height; target_row++) {
    if (nearest(target_row, output->size.height, output->source_height) != source_row) {
      continue;
    }
    unsigned char *row = output->texture + ((size_t)target_row * row_bytes(output));
    if (built) {
      memcpy(row, built, row_bytes(output));
    } else {
      for (unsigned column = 0; column < output->size.width; column++) {
        unsigned source_column = nearest(column, output->size.width, output->source_width);
        store_pixel(output, row, column, rgba + ((size_t)source_column * RGBA_BYTES));
      }
      built = row;
    }
    output->rows_written++;
  }
}

struct jpeg_failure {
  struct jpeg_error_mgr manager;
  jmp_buf jump;
};

static void jpeg_fail(j_common_ptr information) {
  longjmp(((struct jpeg_failure *)(void *)information->err)->jump, 1);
}

static void jpeg_quiet(j_common_ptr information, int level) {
  (void)information;
  (void)level;
}

static image_error decode_jpeg(FILE *source, writer *output, unsigned max_side) {
  struct jpeg_decompress_struct information;
  struct jpeg_failure failure;
  unsigned char *volatile rgba = NULL;
  volatile image_error result = IMAGE_OK;
  information.err = jpeg_std_error(&failure.manager);
  failure.manager.error_exit = jpeg_fail;
  failure.manager.emit_message = jpeg_quiet;
  if (setjmp(failure.jump)) {
    jpeg_destroy_decompress(&information);
    free(rgba);
    return result == IMAGE_OK ? IMAGE_INVALID : result;
  }
  jpeg_create_decompress(&information);
  jpeg_stdio_src(&information, source);
  jpeg_read_header(&information, TRUE);
  JDIMENSION width = information.image_width;
  JDIMENSION height = information.image_height;
  if (
    is_too_large(width, height) || information.jpeg_color_space == JCS_CMYK ||
    information.jpeg_color_space == JCS_YCCK
  ) {
    jpeg_destroy_decompress(&information);
    return IMAGE_UNSUPPORTED;
  }
  // The DCT scales down by up to 8 almost for free, so only the remainder is sampled.
  unsigned longest = width > height ? width : height;
  unsigned wanted = longest < max_side ? longest : max_side;
  information.scale_denom = JPEG_SCALE_DENOMINATOR;
  information.scale_num = ((wanted * JPEG_SCALE_DENOMINATOR) + longest - 1) / longest;
  information.out_color_space = JCS_EXT_RGBA;
  jpeg_start_decompress(&information);
  result = writer_begin(output, information.output_width, information.output_height, 0, max_side);
  rgba = result == IMAGE_OK ? malloc((size_t)information.output_width * RGBA_BYTES) : NULL;
  if (result == IMAGE_OK && !rgba) {
    result = IMAGE_NO_MEMORY;
  }
  while (result == IMAGE_OK && information.output_scanline < information.output_height) {
    unsigned row = information.output_scanline;
    JSAMPROW rows[1] = {rgba};
    jpeg_read_scanlines(&information, rows, 1);
    writer_put_row(output, row, rgba);
  }
  if (result == IMAGE_OK) {
    jpeg_finish_decompress(&information);
  }
  jpeg_destroy_decompress(&information);
  free(rgba);
  return result;
}

static void png_fail(png_structp png, png_const_charp message) {
  (void)message;
  png_longjmp(png, 1);
}

static void png_quiet(png_structp png, png_const_charp message) {
  (void)png;
  (void)message;
}

static image_error decode_png(FILE *source, writer *output, unsigned max_side) {
  png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, png_fail, png_quiet);
  png_infop information = png ? png_create_info_struct(png) : NULL;
  unsigned char *volatile rgba = NULL;
  volatile image_error result = IMAGE_OK;
  if (!information) {
    png_destroy_read_struct(&png, NULL, NULL);
    return IMAGE_NO_MEMORY;
  }
  if (setjmp(png_jmpbuf(png))) {
    png_destroy_read_struct(&png, &information, NULL);
    free(rgba);
    return result == IMAGE_OK ? IMAGE_INVALID : result;
  }
  png_set_user_limits(png, IMAGE_MAX_SOURCE_SIDE, IMAGE_MAX_SOURCE_SIDE);
  png_set_chunk_malloc_max(png, IMAGE_MAX_SOURCE_BYTES);
  png_init_io(png, source);
  png_read_info(png, information);
  int color_type = png_get_color_type(png, information);
  int has_alpha =
    ((unsigned)color_type & PNG_COLOR_MASK_ALPHA) || png_get_valid(png, information, PNG_INFO_tRNS);
  // Adam7 rows are complete only after the last pass, which would need the whole image in memory.
  if (png_get_interlace_type(png, information) != PNG_INTERLACE_NONE) {
    png_destroy_read_struct(&png, &information, NULL);
    return IMAGE_UNSUPPORTED;
  }
  png_set_expand(png);
  png_set_strip_16(png);
  png_set_gray_to_rgb(png);
  png_set_add_alpha(png, FULLY_OPAQUE, PNG_FILLER_AFTER);
  png_read_update_info(png, information);
  png_uint_32 width = png_get_image_width(png, information);
  png_uint_32 height = png_get_image_height(png, information);
  if (png_get_rowbytes(png, information) != (size_t)width * RGBA_BYTES) {
    png_destroy_read_struct(&png, &information, NULL);
    return IMAGE_UNSUPPORTED;
  }
  result = writer_begin(output, width, height, has_alpha, max_side);
  rgba = result == IMAGE_OK ? malloc((size_t)width * RGBA_BYTES) : NULL;
  if (result == IMAGE_OK && !rgba) {
    result = IMAGE_NO_MEMORY;
  }
  for (unsigned row = 0; result == IMAGE_OK && row < height; row++) {
    png_read_row(png, rgba, NULL);
    writer_put_row(output, row, rgba);
  }
  png_destroy_read_struct(&png, &information, NULL);
  free(rgba);
  return result;
}

static int gif_read(GifFileType *gif, GifByteType *bytes, int length) {
  return (int)fread(bytes, 1, (size_t)length, (FILE *)gif->UserData);
}

static image_error gif_skip_extension(GifFileType *gif, int *transparent) {
  int code = 0;
  GifByteType *extension = NULL;
  if (DGifGetExtension(gif, &code, &extension) == GIF_ERROR) {
    return IMAGE_INVALID;
  }
  if (code == GRAPHICS_EXT_FUNC_CODE && extension && extension[0] >= GRAPHICS_CONTROL_BYTES) {
    GraphicsControlBlock control;
    if (DGifExtensionToGCB(extension[0], extension + 1, &control) == GIF_OK) {
      *transparent = control.TransparentColor;
    }
  }
  while (extension) {
    if (DGifGetExtensionNext(gif, &extension) == GIF_ERROR) {
      return IMAGE_INVALID;
    }
  }
  return IMAGE_OK;
}

static void expand_palette(
  const ColorMapObject *palette,
  int transparent,
  const GifPixelType *indices,
  unsigned width,
  unsigned char *rgba
) {
  for (unsigned column = 0; column < width; column++) {
    unsigned char *pixel = rgba + ((size_t)column * RGBA_BYTES);
    int index = indices[column];
    if (index >= palette->ColorCount) {
      memset(pixel, 0, RGBA_BYTES);
      continue;
    }
    pixel[0] = palette->Colors[index].Red;
    pixel[1] = palette->Colors[index].Green;
    pixel[2] = palette->Colors[index].Blue;
    pixel[3] = index == transparent ? 0 : FULLY_OPAQUE;
  }
}

typedef struct {
  unsigned first_row;
  unsigned row_step;
} gif_pass;

static const gif_pass SEQUENTIAL_PASSES[] = {{0, 1}};
static const gif_pass INTERLACED_PASSES[] = {{0, 8}, {4, 8}, {2, 4}, {1, 2}};

static image_error
gif_first_frame(GifFileType *gif, int transparent, writer *output, unsigned max_side) {
  if (DGifGetImageDesc(gif) == GIF_ERROR) {
    return IMAGE_INVALID;
  }
  const ColorMapObject *palette = gif->Image.ColorMap ? gif->Image.ColorMap : gif->SColorMap;
  if (!palette || gif->Image.Width <= 0 || gif->Image.Height <= 0) {
    return IMAGE_INVALID;
  }
  unsigned width = (unsigned)gif->Image.Width;
  unsigned height = (unsigned)gif->Image.Height;
  image_error result =
    writer_begin(output, width, height, transparent != NO_TRANSPARENT_COLOR, max_side);
  GifPixelType *indices = result == IMAGE_OK ? malloc(width) : NULL;
  unsigned char *rgba = indices ? malloc((size_t)width * RGBA_BYTES) : NULL;
  if (result == IMAGE_OK && !rgba) {
    result = IMAGE_NO_MEMORY;
  }
  const gif_pass *passes = gif->Image.Interlace ? INTERLACED_PASSES : SEQUENTIAL_PASSES;
  size_t pass_count = gif->Image.Interlace ? sizeof INTERLACED_PASSES / sizeof INTERLACED_PASSES[0]
                                           : sizeof SEQUENTIAL_PASSES / sizeof SEQUENTIAL_PASSES[0];
  for (size_t pass = 0; result == IMAGE_OK && pass < pass_count; pass++) {
    const gif_pass *current = &passes[pass];
    for (unsigned row = current->first_row; result == IMAGE_OK && row < height;
         row += current->row_step) {
      if (DGifGetLine(gif, indices, (int)width) == GIF_ERROR) {
        result = IMAGE_INVALID;
        break;
      }
      expand_palette(palette, transparent, indices, width, rgba);
      writer_put_row(output, row, rgba);
    }
  }
  free(indices);
  free(rgba);
  return result;
}

static image_error decode_gif(FILE *source, writer *output, unsigned max_side) {
  int error = 0;
  GifFileType *gif = DGifOpen(source, gif_read, &error);
  if (!gif) {
    return IMAGE_INVALID;
  }
  int transparent = NO_TRANSPARENT_COLOR;
  image_error result = IMAGE_INVALID;
  for (;;) {
    GifRecordType type = UNDEFINED_RECORD_TYPE;
    if (DGifGetRecordType(gif, &type) == GIF_ERROR || type == TERMINATE_RECORD_TYPE) {
      break;
    }
    if (type == IMAGE_DESC_RECORD_TYPE) {
      result = gif_first_frame(gif, transparent, output, max_side);
      break;
    }
    if (type == EXTENSION_RECORD_TYPE && gif_skip_extension(gif, &transparent) != IMAGE_OK) {
      break;
    }
  }
  DGifCloseFile(gif, &error);
  return result;
}

static unsigned char *read_whole(FILE *source, size_t *length) {
  if (fseek(source, 0, SEEK_END)) {
    return NULL;
  }
  long size = ftell(source);
  if (size <= 0 || size > IMAGE_MAX_SOURCE_BYTES || fseek(source, 0, SEEK_SET)) {
    return NULL;
  }
  unsigned char *bytes = malloc((size_t)size);
  if (bytes && fread(bytes, (size_t)size, 1, source) != 1) {
    free(bytes);
    return NULL;
  }
  *length = (size_t)size;
  return bytes;
}

static image_error
decode_webp_frame(const uint8_t *bytes, size_t length, writer *output, unsigned max_side) {
  WebPDecoderConfig config;
  if (
    !WebPInitDecoderConfig(&config) ||
    WebPGetFeatures(bytes, length, &config.input) != VP8_STATUS_OK
  ) {
    return IMAGE_INVALID;
  }
  if (is_too_large((unsigned)config.input.width, (unsigned)config.input.height)) {
    return IMAGE_UNSUPPORTED;
  }
  unsigned width = 0;
  unsigned height = 0;
  fit((unsigned)config.input.width, (unsigned)config.input.height, max_side, &width, &height);
  config.options.use_scaling = width != (unsigned)config.input.width;
  config.options.scaled_width = (int)width;
  config.options.scaled_height = (int)height;
  config.output.colorspace = MODE_RGBA;
  if (WebPDecode(bytes, length, &config) != VP8_STATUS_OK) {
    return IMAGE_INVALID;
  }
  const WebPRGBABuffer *pixels = &config.output.u.RGBA;
  image_error result = writer_begin(output, width, height, config.input.has_alpha, max_side);
  for (unsigned row = 0; result == IMAGE_OK && row < height; row++) {
    writer_put_row(output, row, pixels->rgba + ((size_t)row * (size_t)pixels->stride));
  }
  WebPFreeDecBuffer(&config.output);
  return result;
}

static image_error decode_webp(FILE *source, writer *output, unsigned max_side) {
  size_t length = 0;
  unsigned char *bytes = read_whole(source, &length);
  if (!bytes) {
    return IMAGE_UNSUPPORTED;
  }
  WebPData data = {bytes, length};
  WebPDemuxer *demuxer = WebPDemux(&data);
  WebPIterator frame;
  image_error result = IMAGE_INVALID;
  if (demuxer && WebPDemuxGetFrame(demuxer, 1, &frame)) {
    result = decode_webp_frame(frame.fragment.bytes, frame.fragment.size, output, max_side);
    WebPDemuxReleaseIterator(&frame);
  }
  WebPDemuxDelete(demuxer);
  free(bytes);
  return result;
}

typedef image_error (*decoder)(FILE *source, writer *output, unsigned max_side);

static int has_bytes_at(
  const unsigned char *signature,
  size_t length,
  size_t offset,
  const unsigned char *expected,
  size_t expected_length
) {
  return length >= offset + expected_length &&
         memcmp(signature + offset, expected, expected_length) == 0;
}

static decoder decoder_for(const unsigned char *signature, size_t length) {
  static const unsigned char jpeg[] = {0xFF, 0xD8, 0xFF};
  static const unsigned char png[] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  static const unsigned char gif87[] = {'G', 'I', 'F', '8', '7', 'a'};
  static const unsigned char gif89[] = {'G', 'I', 'F', '8', '9', 'a'};
  static const unsigned char riff[] = {'R', 'I', 'F', 'F'};
  static const unsigned char webp[] = {'W', 'E', 'B', 'P'};
  if (has_bytes_at(signature, length, 0, jpeg, sizeof jpeg)) {
    return decode_jpeg;
  }
  if (has_bytes_at(signature, length, 0, png, sizeof png)) {
    return decode_png;
  }
  if (
    has_bytes_at(signature, length, 0, gif87, sizeof gif87) ||
    has_bytes_at(signature, length, 0, gif89, sizeof gif89)
  ) {
    return decode_gif;
  }
  if (
    has_bytes_at(signature, length, 0, riff, sizeof riff) &&
    has_bytes_at(signature, length, WEBP_FORMAT_OFFSET, webp, sizeof webp)
  ) {
    return decode_webp;
  }
  return NULL;
}

image_error image_convert(
  const char *source_path,
  const char *target_path,
  const image_options *options,
  image_size *size
) {
  memset(size, 0, sizeof *size);
  unsigned max_side = options->max_side;
  if (max_side == 0 || max_side > IMAGE_MAX_SIDE) {
    max_side = IMAGE_MAX_SIDE;
  }
  FILE *source = fopen(source_path, "rb");
  if (!source) {
    return IMAGE_STORAGE;
  }
  unsigned char signature[SIGNATURE_BYTES];
  size_t length = fread(signature, 1, sizeof signature, source);
  decoder decode = decoder_for(signature, length);
  if (!decode || fseek(source, 0, SEEK_SET)) {
    fclose(source);
    return IMAGE_UNSUPPORTED;
  }
  writer output = {.target = fopen(target_path, "wb"), .pixels = options->pixels};
  image_error result = output.target ? decode(source, &output, max_side) : IMAGE_STORAGE;
  if (result == IMAGE_OK && output.rows_written < output.size.height) {
    result = IMAGE_INVALID;
  }
  if (result == IMAGE_OK) {
    result = writer_finish(&output);
  }
  if (output.target && fclose(output.target) && result == IMAGE_OK) {
    result = IMAGE_STORAGE;
  }
  fclose(source);
  free(output.texture);
  if (result == IMAGE_OK) {
    *size = output.size;
  } else {
    remove(target_path);
  }
  return result;
}

const char *image_error_name(image_error error) {
  switch (error) {
  case IMAGE_OK:
    return "ok";
  case IMAGE_UNSUPPORTED:
    return "unsupported";
  case IMAGE_INVALID:
    return "invalid";
  case IMAGE_NO_MEMORY:
    return "no_memory";
  case IMAGE_STORAGE:
    return "storage";
  }
  return "unknown";
}
