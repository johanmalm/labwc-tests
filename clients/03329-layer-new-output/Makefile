CFLAGS = -g -Wall `pkg-config --cflags gtk+-3.0 gtk-layer-shell-0` 
LDFLAGS = `pkg-config --libs gtk+-3.0 gtk-layer-shell-0`

all:
	gcc $(CFLAGS) -o main main.c $(LDFLAGS)
