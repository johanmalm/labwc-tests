CC ?= gcc
PKG_CONFIG ?= pkg-config

CFLAGS += -g -Wall $(shell $(PKG_CONFIG) --cflags wayland-client)
LDFLAGS += $(shell $(PKG_CONFIG) --libs wayland-client)

WAYLAND_PROTOCOLS_DIR := $(shell $(PKG_CONFIG) --variable=pkgdatadir wayland-protocols)
PROTOCOL_XML := $(WAYLAND_PROTOCOLS_DIR)/staging/ext-session-lock/ext-session-lock-v1.xml
PROTOCOL_HEADER := ext-session-lock-v1-client-protocol.h
PROTOCOL_CODE := ext-session-lock-v1-protocol.c

TARGET := wayland-client

SRCS := main.c $(PROTOCOL_CODE)
OBJS := $(SRCS:.c=.o)

.PHONY: all clean

all: $(TARGET)

main.o: $(PROTOCOL_HEADER)

$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $@ $(LDFLAGS)

$(PROTOCOL_HEADER): $(PROTOCOL_XML)
	wayland-scanner client-header $< $@

$(PROTOCOL_CODE): $(PROTOCOL_XML)
	wayland-scanner private-code $< $@

clean:
	rm -f $(TARGET) $(OBJS) $(PROTOCOL_HEADER) $(PROTOCOL_CODE)
