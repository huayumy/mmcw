CC ?= cc
CFLAGS ?= -std=c17 -O2 -Wall -Wextra -Wpedantic
override CPPFLAGS += -Isrc
LDFLAGS ?=
LDLIBS ?=
EXEEXT ?=
TARGET ?= mmcw$(EXEEXT)

PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
MANDIR ?= $(PREFIX)/share/man
DOCDIR ?= $(PREFIX)/share/doc/mmcw
LICENSEDIR ?= $(PREFIX)/share/licenses/mmcw
DESTDIR ?=

SRC := $(wildcard src/*.c)
OBJ := $(SRC:.c=.o)
DEP := $(OBJ:.o=.d)

.PHONY: all test install uninstall clean

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(LDFLAGS) $(OBJ) -o $@ $(LDLIBS)

src/%.o: src/%.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

test: $(TARGET)
	./tests/run.sh ./$(TARGET)

install: $(TARGET)
	install -d "$(DESTDIR)$(BINDIR)"
	install -m 0755 "$(TARGET)" "$(DESTDIR)$(BINDIR)/mmcw$(EXEEXT)"
	install -d "$(DESTDIR)$(DOCDIR)"
	install -m 0644 README.md "$(DESTDIR)$(DOCDIR)/README.md"
	install -d "$(DESTDIR)$(LICENSEDIR)"
	install -m 0644 LICENSE "$(DESTDIR)$(LICENSEDIR)/LICENSE"
	install -d "$(DESTDIR)$(MANDIR)/man1"
	install -m 0644 docs/mmcw.1 "$(DESTDIR)$(MANDIR)/man1/mmcw.1"

uninstall:
	rm -f "$(DESTDIR)$(BINDIR)/mmcw"
	rm -f "$(DESTDIR)$(DOCDIR)/README.md"
	rm -f "$(DESTDIR)$(LICENSEDIR)/LICENSE"
	rm -f "$(DESTDIR)$(MANDIR)/man1/mmcw.1"

clean:
	rm -f $(OBJ) $(DEP) mmcw mmcw.exe

-include $(DEP)
