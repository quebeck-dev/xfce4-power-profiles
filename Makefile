PREFIX ?= $(HOME)/.local
MULTIARCH := $(shell gcc -print-multiarch)
LIBDIR ?= $(PREFIX)/lib/$(MULTIARCH)
DATADIR ?= $(PREFIX)/share
PLUGIN_LIB := $(LIBDIR)/xfce4/panel/plugins
PLUGIN_DATA := $(DATADIR)/xfce4/panel/plugins

GTK_CFLAGS := $(shell pkg-config --cflags gtk+-3.0)
GTK_LIBS := $(shell pkg-config --libs gtk+-3.0)

ifeq ($(shell pkg-config --exists libxfce4panel-2.0 && echo yes),yes)
PANEL_CFLAGS := $(shell pkg-config --cflags libxfce4panel-2.0)
PANEL_LIBS := $(shell pkg-config --libs libxfce4panel-2.0)
else
PANEL_CFLAGS := -I/usr/include/xfce4/libxfce4panel-2.0
PANEL_LIBS := -lxfce4panel-2.0
endif

# The runtime library is installed as libxfce4panel-2.0.so.4. The unversioned
# linker name comes from the -dev package; use the SONAME when that is absent.
ifeq ($(wildcard /usr/lib/$(MULTIARCH)/libxfce4panel-2.0.so),)
PANEL_LIBS := $(filter-out -lxfce4panel-2.0,$(PANEL_LIBS)) -L/usr/lib/$(MULTIARCH) -l:libxfce4panel-2.0.so.4
endif

CFLAGS ?= -O2 -Wall -Wextra
CPPFLAGS += $(GTK_CFLAGS) $(PANEL_CFLAGS)
LIBS += $(GTK_LIBS) $(PANEL_LIBS)

.PHONY: all install uninstall clean

all: libpowerprofiles.so

libpowerprofiles.so: src/plugin.c src/icon.c src/icon.h
	$(CC) -shared -fPIC $(CPPFLAGS) $(CFLAGS) -o $@ src/plugin.c src/icon.c $(LIBS)

install: libpowerprofiles.so powerprofiles.desktop
	install -d $(DESTDIR)$(PLUGIN_LIB) $(DESTDIR)$(PLUGIN_DATA)
	install -m 755 libpowerprofiles.so $(DESTDIR)$(PLUGIN_LIB)/libpowerprofiles.so
	install -m 644 powerprofiles.desktop $(DESTDIR)$(PLUGIN_DATA)/powerprofiles.desktop

uninstall:
	rm -f $(DESTDIR)$(PLUGIN_LIB)/libpowerprofiles.so $(DESTDIR)$(PLUGIN_DATA)/powerprofiles.desktop

clean:
	rm -f libpowerprofiles.so
