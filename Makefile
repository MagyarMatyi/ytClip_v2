# Build with MinGW-w64 (on Windows: MSYS2 "mingw64" shell; on Linux/macOS: cross-compiler).
#   make            -> build/ytclip.exe and dist/ytclip-setup.exe
#   make app        -> only the application
#   make clean
ifeq ($(OS),Windows_NT)
  CC      ?= gcc
  WINDRES ?= windres
else
  CC      = x86_64-w64-mingw32-gcc
  WINDRES = x86_64-w64-mingw32-windres
endif

CFLAGS  = -O2 -Wall -Wextra -Isrc
LDFLAGS = -mwindows -static -s

.PHONY: all app installer clean
all: app installer
app: build/ytclip.exe
installer: dist/ytclip-setup.exe

build/app_res.o: res/app.rc res/app.manifest res/ytclip.ico res/versioninfo.rc.inc src/version.h src/resource.h
	@mkdir -p build
	$(WINDRES) -Isrc -Ires -O coff $< $@

build/ytclip.exe: src/ytclip.c build/app_res.o src/version.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ src/ytclip.c build/app_res.o -lshell32 -lole32 -ladvapi32

build/installer_res.o: res/installer.rc res/app.manifest res/ytclip.ico res/versioninfo.rc.inc build/ytclip.exe src/version.h src/resource.h
	$(WINDRES) -Isrc -Ires -O coff $< $@

dist/ytclip-setup.exe: src/installer.c build/installer_res.o src/version.h
	@mkdir -p dist
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ src/installer.c build/installer_res.o \
	    -lwinhttp -lcrypt32 -ladvapi32 -lshell32 -lole32 -luuid -lcomctl32

clean:
	rm -rf build dist
