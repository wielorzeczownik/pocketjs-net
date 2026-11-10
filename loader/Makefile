vpath %.c ../core
TARGET = pocketloader
OBJS = main.o mailbox.o device.o device_info.o https.o hardware_random.o log.o \
	psptime.o request.o image.o wifi.o root_certificates.o
INCDIR = . ../core
LIBS = $(DEPS_LIBS)
include ../core/deps.mk
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
