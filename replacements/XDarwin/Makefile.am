noinst_LIBRARIES = libdarwinShared.a

AM_CFLAGS = @XORG_CFLAGS@ @DIX_CFLAGS@
AM_CPPFLAGS = @XORG_CFLAGS@ @DIX_CFLAGS@
INCLUDES = @XORG_INCS@

DEFS = @DEFS@ -DUSE_NEW_CLUT

SUBDIRS = \
	  iokit \
	  .

libdarwinShared_a_SOURCES = darwin.c \
			  darwinEvents.c \
			  darwinKeyboard.c

bin_PROGRAMS = XDarwin
XDarwin_SOURCES = \
                  $(top_srcdir)/fb/fbcmap_mi.c \
                  $(top_srcdir)/mi/miinitext.c \
                  $(top_srcdir)/Xi/stubs.c

XDarwin_LDADD = \
		$(XORG_CORE_LIBS) \
		./libdarwinShared.a \
		./iokit/libiokit.a \
		$(DARWIN_LIBS) \
		$(XSERVER_LIBS)

XDarwin_LDFLAGS =  \
                 -Wl,-u,_miDCInitialize \
                 -Wl,-framework,IOKit \
                 -Wl,-framework,CoreFoundation

XDarwin_CFLAGS = -DINXDARWIN

man1_MANS = XDarwin.man

install-exec-hook:
	(cd $(DESTDIR)$(bindir) && rm -f X && $(LN_S) XDarwin$(EXEEXT) X)

relink:
	rm -f XDarwin && $(MAKE) XDarwin

EXTRA_DIST = \
	darwinClut8.h \
	darwin.h \
	darwinKeyboard.h \
	XDarwin.man
