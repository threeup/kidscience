CC ?= gcc
CFLAGS ?= -O2 -Wall -std=c99 -D_DEFAULT_SOURCE
TARGET = kids_physics
SRCS = src/main.c

# Detect platform if not specified
PLATFORM ?= PLATFORM_DRM

ifeq ($(PLATFORM),PLATFORM_DRM)
    # Native DRM/KMS Framebuffer mode (No X11, direct GPU & evdev touch)
    CFLAGS += -DPLATFORM_DRM -DEGL_NO_X11
    INCLUDE_PATHS = -Isrc -I/usr/include/libdrm -I/usr/include/libevdev-1.0
    LDFLAGS = -lraylib -lGLESv2 -lEGL -ldrm -lgbm -levdev -ludev -lasound -lm -lpthread -ldl
else
    # Fallback Desktop / X11 mode
    INCLUDE_PATHS = -Isrc
    LDFLAGS = -lraylib -lGL -lm -lpthread -ldl -lrt -lX11
endif

all: $(TARGET)

$(TARGET): $(SRCS) src/sounds.h
	$(CC) $(CFLAGS) $(INCLUDE_PATHS) $(SRCS) -o $(TARGET) $(LDFLAGS)

clean:
	rm -f $(TARGET)

install: $(TARGET)
	install -d /usr/local/bin
	install -m 755 $(TARGET) /usr/local/bin/

.PHONY: all clean install
