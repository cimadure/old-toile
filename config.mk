# config.mk — build variables for Toile

PREFIX   = /usr/local
MANPREFIX = $(PREFIX)/share/man
HOST_ARCH = x86_64

PKG      = gtk+-3.0 webkit2gtk-4.1
INCS     = $(shell pkg-config --cflags $(PKG))
LIBS     = $(shell pkg-config --libs   $(PKG))

CFLAGS   = -std=c99 -Wall -Wextra -O2 -flto $(INCS) -DPREFIX=\"$(PREFIX)\"
LDFLAGS  = $(LIBS) -flto

CC       = cc
