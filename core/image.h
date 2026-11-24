#ifndef IMAGE_H
#define IMAGE_H

#define IMAGE_MAX_SIDE 512
#define IMAGE_MAX_SOURCE_SIDE 8192
#define IMAGE_MAX_SOURCE_BYTES (1024L * 1024L)
#define IMAGE_HEADER_BYTES 8
#define IMAGE_TRAILER_BYTES 4

typedef enum {
  IMAGE_OK = 0,
  IMAGE_UNSUPPORTED,
  IMAGE_INVALID,
  IMAGE_NO_MEMORY,
  IMAGE_STORAGE,
} image_error;

typedef enum {
  IMAGE_PIXELS_AUTOMATIC = -1,
  IMAGE_PIXELS_5650 = 0,
  IMAGE_PIXELS_8888 = 3,
} image_pixels;

typedef struct {
  unsigned max_side;
  image_pixels pixels;
} image_options;

typedef struct {
  unsigned width;
  unsigned height;
  unsigned texture_width;
  unsigned texture_height;
} image_size;

image_error image_convert(
  const char *source_path,
  const char *target_path,
  const image_options *options,
  image_size *size
);

const char *image_error_name(image_error error);

#endif
