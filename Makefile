# glance — a terminal Markdown reader/editor in C.
#   glance         the TUI: Reader + Insert + Split modes, vault navigation
#   glance-render  render-only CLI: Markdown -> ANSI on stdout (file or stdin)
#   Glance.app     macOS read-only preview, launched by glance FILE --ui
#   glance-preview Linux read-only preview (GTK4 + WebKitGTK), same launcher
#   make test      end-to-end scenarios (tests/e2e) against the built binaries;
#                  make test SAN=1 runs them on sanitizer builds (UBSan, + ASan
#                  where its runtime can initialize)
#   make check     the gate: build, tests, sanitizers and lints (scripts/check.py)
#   make test-ui   the native-preview WebKit suite (macOS, needs a GUI session)
CC      ?= cc
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter
CFLAGS  += $(shell pkg-config --cflags md4c notcurses)
# glibc hides POSIX behind -std=c11, and an undeclared strdup returns a cut pointer.
ifeq ($(shell uname -s),Linux)
CFLAGS  += -D_GNU_SOURCE
endif

MD4C_LIBS := $(shell pkg-config --libs md4c)
NC_LIBS   := $(shell pkg-config --libs notcurses)

SRC := src

# Install the CLIs and native companion under PREFIX (e.g. PREFIX=~/.local).
PREFIX ?= /usr/local
# zsh and sh leave the ~ of PREFIX=~/.local alone, and quoted below it would name a real folder.
ifneq ($(filter ~ ~/%,$(firstword $(PREFIX))),)
override PREFIX := $(HOME)$(patsubst ~%,%,$(firstword $(PREFIX)))$(if $(word 2,$(PREFIX)), $(wordlist 2,$(words $(PREFIX)),$(PREFIX)))
endif
BINDIR := $(DESTDIR)$(PREFIX)/bin
APPDIR := $(DESTDIR)$(PREFIX)/libexec/glance
PREVIEW_APP := build/Glance.app
PREVIEW_CORE := $(SRC)/preview.c $(SRC)/doc_html.c $(SRC)/frontmatter.c $(SRC)/theme.c $(SRC)/highlight.c \
                $(SRC)/preprocess.c $(SRC)/source.c $(SRC)/user_config.c $(SRC)/fs_save.c $(SRC)/util.c
ifeq ($(shell uname -s),Darwin)
NATIVE_APP := $(PREVIEW_APP)/Contents/MacOS/Glance \
              $(PREVIEW_APP)/Contents/Info.plist \
              $(PREVIEW_APP)/Contents/Resources/Glance.icns
endif
# Linux builds the preview only when GTK4 + WebKitGTK 6.0 dev packages are present.
ifeq ($(shell uname -s),Linux)
LINUX_PREVIEW := $(shell pkg-config --exists gtk4 webkitgtk-6.0 && echo glance-preview)
endif
ifneq ($(LINUX_PREVIEW),)
NATIVE_APP := glance-preview
GTK_FLAGS = $(shell pkg-config --cflags --libs gtk4 webkitgtk-6.0)
endif

# renderer + shared helpers, linked into both binaries
CORE := $(SRC)/render.c $(SRC)/doc_ansi.c $(SRC)/doc_html.c $(SRC)/html_images.c $(SRC)/preprocess.c $(SRC)/source.c $(SRC)/theme.c \
        $(SRC)/search.c $(SRC)/toc.c $(SRC)/fs_save.c $(SRC)/fence.c $(SRC)/vault.c $(SRC)/ignore.c $(SRC)/names.c $(SRC)/graph.c \
        $(SRC)/highlight.c $(SRC)/image_size.c $(SRC)/frontmatter.c $(SRC)/user_config.c $(SRC)/util.c
HDRS := $(wildcard $(SRC)/*.h)   # rebuild on any header change

.PHONY: all check warnings test test-ui clean install uninstall

all: glance glance-render $(NATIVE_APP)

GUI := $(SRC)/main.c $(SRC)/tui.c $(SRC)/editor.c $(SRC)/draft.c $(SRC)/fswatch.c $(SRC)/tty_feed.c \
       $(SRC)/clipboard.c $(SRC)/completion.c $(SRC)/agent.c $(SRC)/agent_context.c $(SRC)/meta.c $(SRC)/legend.c $(SRC)/doc_cols.c \
       $(SRC)/progress.c $(SRC)/section.c $(SRC)/heading.c $(SRC)/ambiguous.c $(SRC)/receipt.c $(SRC)/bm25.c $(SRC)/terms.c $(SRC)/extract.c \
       $(SRC)/context.c $(SRC)/edit.c $(SRC)/create.c $(SRC)/json.c $(SRC)/mcp.c \
       $(SRC)/export.c $(SRC)/fuzzy.c $(SRC)/doctor.c $(SRC)/assets.c $(SRC)/seed.c $(SRC)/preview.c \
       $(SRC)/agent_vault.c $(SRC)/limit.c $(SRC)/graph_rank.c
glance: $(GUI) $(CORE) $(HDRS) | $(NATIVE_APP)
	$(CC) $(CFLAGS) -o $@ $(GUI) $(CORE) $(MD4C_LIBS) $(NC_LIBS) -lm

glance-render: $(SRC)/main_render.c $(CORE) $(HDRS)
	$(CC) $(CFLAGS) -o $@ $(SRC)/main_render.c $(CORE) $(MD4C_LIBS)

$(PREVIEW_APP)/Contents/MacOS/Glance: $(SRC)/preview_macos.m $(PREVIEW_CORE) $(HDRS)
	mkdir -p $(PREVIEW_APP)/Contents/MacOS
	$(CC) $(CFLAGS) -fobjc-arc -o $@ \
	  $(SRC)/preview_macos.m $(PREVIEW_CORE) $(MD4C_LIBS) -framework Cocoa -framework WebKit -framework UniformTypeIdentifiers

glance-preview: $(SRC)/preview_linux.c $(PREVIEW_CORE) $(HDRS)
	$(CC) $(CFLAGS) -o $@ $(SRC)/preview_linux.c $(PREVIEW_CORE) $(MD4C_LIBS) $(GTK_FLAGS)

# Refresh the bundle timestamp so Launch Services notices changed metadata.
$(PREVIEW_APP)/Contents/Info.plist: macos/Info.plist
	mkdir -p $(dir $@)
	cp $< $@
	touch $(PREVIEW_APP)

# Generate the standard and Retina representations from the approved artwork.
$(PREVIEW_APP)/Contents/Resources/Glance.icns: macos/Glance.png
	mkdir -p $(dir $@) build/Glance.iconset
	@set -e; for size in 16 32 128 256 512; do \
		sips -z $$size $$size $< --out build/Glance.iconset/icon_$${size}x$${size}.png >/dev/null; \
		pixels=$$((size * 2)); \
		sips -z $$pixels $$pixels $< --out build/Glance.iconset/icon_$${size}x$${size}@2x.png >/dev/null; \
	done
	iconutil --convert icns build/Glance.iconset --output $@
	rm -rf build/Glance.iconset
	touch $(PREVIEW_APP)

# Requires a macOS graphical session; verifies the real WebKit document.
test-ui: all
	$(CC) $(CFLAGS) -fobjc-arc -o build-t-preview-ui \
	  tests/preview_ui_test.m $(PREVIEW_CORE) $(MD4C_LIBS) -framework Cocoa -framework WebKit -framework UniformTypeIdentifiers
	./build-t-preview-ui
	rm -f build-t-preview-ui

# Tests are end-to-end only: tests/e2e/run.py drives the built binaries
# (glance, glance-render, glance mcp) and checks output, exit status and files
# against the checks in review/. `make test SAN=1` runs the same scenarios
# against copies built under build/san/ with -fsanitize (address,undefined where
# an asan binary can start, undefined alone otherwise; see sanitizers.sh).
# -fno-sanitize-recover makes any undefined behaviour abort the scenario.
ifeq ($(SAN),1)
SANDIR := build/san
SANITIZE := $(shell sh tests/e2e/sanitizers.sh "$(CC)")
SANFLAGS := -g -fno-omit-frame-pointer -fsanitize=$(SANITIZE) -fno-sanitize-recover=undefined
TEST_BINS := $(SANDIR)/glance $(SANDIR)/glance-render
# notcurses installs its own signal stack, and ASan aborts when it unmaps "its" one.
TEST_ENV := GLANCE_BIN_DIR="$(CURDIR)/$(SANDIR)" ASAN_OPTIONS=use_sigaltstack=0

# Rewritten only when the compiler, its flags or the link libraries change, so a different probe
# result or CFLAGS rebuilds both sanitizer binaries instead of reusing stale ones.
$(SANDIR)/flags: FORCE
	@mkdir -p $(SANDIR)
	@echo "$(CC) $(CFLAGS) $(SANFLAGS) $(MD4C_LIBS) $(NC_LIBS)" | cmp -s - $@ || echo "$(CC) $(CFLAGS) $(SANFLAGS) $(MD4C_LIBS) $(NC_LIBS)" > $@

$(SANDIR)/glance: $(GUI) $(CORE) $(HDRS) $(SANDIR)/flags
	@mkdir -p $(SANDIR)
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ $(GUI) $(CORE) $(MD4C_LIBS) $(NC_LIBS) -lm

$(SANDIR)/glance-render: $(SRC)/main_render.c $(CORE) $(HDRS) $(SANDIR)/flags
	@mkdir -p $(SANDIR)
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ $(SRC)/main_render.c $(CORE) $(MD4C_LIBS)
else
TEST_BINS := glance glance-render
TEST_ENV := GLANCE_BIN_DIR="$(CURDIR)"
endif

FORCE:
.PHONY: FORCE

# Every source this platform builds, with the build's own flags; `make` alone skips
# files it has already compiled, so scripts/check.py runs this instead.
warnings:
	$(CC) $(CFLAGS) -Werror -fsyntax-only $(filter-out $(SRC)/preview_linux.c,$(wildcard $(SRC)/*.c))
ifeq ($(shell uname -s),Darwin)
	$(CC) $(CFLAGS) -Werror -fobjc-arc -fsyntax-only $(SRC)/preview_macos.m
endif
ifneq ($(LINUX_PREVIEW),)
	$(CC) $(CFLAGS) -Werror -fsyntax-only $(SRC)/preview_linux.c $(shell pkg-config --cflags gtk4 webkitgtk-6.0)
endif

# The one gate, locally and in CI: every check runs, every failure is listed.
check:
	python3 scripts/check.py

test: $(TEST_BINS)
	$(TEST_ENV) python3 tests/e2e/run.py

# Install both binaries onto PATH and the native companion under libexec.
install: all
	install -d "$(BINDIR)"
	install -m 755 glance "$(BINDIR)/glance"
	install -m 755 glance-render "$(BINDIR)/glance-render"
ifeq ($(shell uname -s),Darwin)
	install -d "$(APPDIR)"
	ditto $(PREVIEW_APP) "$(APPDIR)/Glance.app"
	touch "$(APPDIR)/Glance.app"
endif
ifneq ($(LINUX_PREVIEW),)
	install -d "$(APPDIR)" "$(DESTDIR)$(PREFIX)/share/applications"
	install -m 755 glance-preview "$(APPDIR)/glance-preview"
	printf '%s\n' '[Desktop Entry]' 'Type=Application' 'Name=Glance' \
	  'Comment=Read-only Markdown preview' 'Exec=$(PREFIX)/libexec/glance/glance-preview %F' \
	  'MimeType=text/markdown;' 'Categories=Utility;TextTools;' 'Terminal=false' \
	  > "$(DESTDIR)$(PREFIX)/share/applications/glance.desktop"
endif
	@echo "installed glance and glance-render to $(BINDIR)"

uninstall:
	rm -f "$(BINDIR)/glance" "$(BINDIR)/glance-render"
	rm -rf "$(APPDIR)/Glance.app"
	rm -f "$(APPDIR)/glance-preview" "$(DESTDIR)$(PREFIX)/share/applications/glance.desktop"

clean:
	rm -f glance glance-render glance-preview build-t-*
	rm -rf build *.dSYM
