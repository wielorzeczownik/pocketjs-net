vpath %.c ../../core
TARGET = consoletests
OBJS = main.o device.o device_info.o https.o hardware_random.o log.o \
	psptime.o image.o wifi.o root_certificates.o
INCDIR = . ../../core
LIBS = -lunity $(DEPS_LIBS)
include ../../core/deps.mk
INCDIR += $(CONAN_ROOT_UNITY)/include/unity
LIBDIR += $(CONAN_ROOT_UNITY)/lib
PSP_EBOOT_TITLE = pocketjs-net tests
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
