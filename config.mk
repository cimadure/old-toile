# config.mk — build variables for Toile

PREFIX   = /usr/local
MANPREFIX = $(PREFIX)/share/man

PKG      = gtk+-3.0 webkit2gtk-4.1
INCS     = $(shell pkg-config --cflags $(PKG))
LIBS     = $(shell pkg-config --libs   $(PKG))

CFLAGS   = -std=c99 -Wall -Wextra -O2 -flto -fstack-protector-strong \
           -D_FORTIFY_SOURCE=2 -Wformat -Wformat-security \
           $(INCS) -DPREFIX=\"$(PREFIX)\"
LDFLAGS  = $(LIBS) -flto -s -Wl,-z,relro,-z,now

CC       = cc
