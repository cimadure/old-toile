# config.mk — build variables for Toile

VERSION  = 1.5
PREFIX   = /usr/local

# Web engine: webkit (WebKitGTK 4.1) or soie (experimental). Soie is
# taken from the source tree in SOIE when built there (make), else from
# its installed soie-gtk.pc. Run make clean after switching.
ENGINE   = webkit
SOIE     = $(abspath ../soie)

ifeq ($(ENGINE),soie)
PKG      = soie-gtk
PKGCONF  = PKG_CONFIG_PATH=$(SOIE):$$PKG_CONFIG_PATH pkg-config
INCS     = $(shell $(PKGCONF) --cflags $(PKG)) -DENGINE_SOIE
LIBS     = $(shell $(PKGCONF) --libs   $(PKG))
else
PKG      = gtk+-3.0 webkit2gtk-4.1
INCS     = $(shell pkg-config --cflags $(PKG))
LIBS     = $(shell pkg-config --libs   $(PKG))
endif

CFLAGS   = -std=c99 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -O2 -flto -fstack-protector-strong \
           -D_FORTIFY_SOURCE=2 -Wformat -Wformat-security \
           $(INCS) -DPREFIX=\"$(PREFIX)\" -DVERSION=\"$(VERSION)\" \
           -DLOCALEDIR=\"$(PREFIX)/share/locale\"
LDFLAGS  = $(LIBS) -flto -s -Wl,-z,relro,-z,now

CC       = cc
