CORE := $(dir $(lastword $(MAKEFILE_LIST)))
include $(CORE)../deps/conandeps.mk

DEP_ROOTS := $(CONAN_ROOT_LIBCURL) $(CONAN_ROOT_MBEDTLS) $(CONAN_ROOT_ZLIB) $(CONAN_ROOT_CJSON) \
	$(CONAN_ROOT_LIBJPEG_TURBO) $(CONAN_ROOT_LIBPNG) $(CONAN_ROOT_GIFLIB) $(CONAN_ROOT_LIBWEBP)
INCDIR += $(addsuffix /include,$(DEP_ROOTS)) $(CORE)config
LIBDIR += $(addsuffix /lib,$(DEP_ROOTS))
CFLAGS += -O2 -G0 -Wall -Wextra -Wconversion -Wsign-conversion -Wshadow -Wstrict-prototypes -Werror
CFLAGS += $(if $(EMULATOR_WEAK_RANDOM),-DEMULATOR_WEAK_RANDOM)
CFLAGS += '-DMBEDTLS_USER_CONFIG_FILE=<mbedtls_psp.h>' -DCURL_STATICLIB
BUILD_PRX = 1
EXTRA_TARGETS = EBOOT.PBP
# Do not add net, utility, RTC, pspnet or apctl: psp-gcc and build.mak already link them, and
# listing them twice splits the import tables so calls reach the wrong functions (-0x6C00).
DEPS_LIBS = -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lcjson \
	-lwebpdemux -lwebpdecoder -lpng -ljpeg -lgif -lz \
	-lpspkubridge -lpspsystemctrl_user -lpspwlan

ROOT_CERTIFICATES_FILE := $(CONAN_ROOT_CA_CERTIFICATES)/res/cacert.pem
root_certificates.o: $(CORE)root_certificates.S $(ROOT_CERTIFICATES_FILE)
	psp-gcc -c -DROOT_CERTIFICATES_FILE='"$(ROOT_CERTIFICATES_FILE)"' -o $@ $<

.DEFAULT_GOAL := all
