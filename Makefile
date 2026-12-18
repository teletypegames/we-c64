# WE64: build the C64 program, and run the host tests.
#
#   make          build/we64.prg and build/we64.d64 (cc65, ip65 from vendor/)
#   make we-c64.prg   the PRG under the name the WarpEngine c64 pipeline builds
#   make test     the host tests: test/*_test.c with TEST_ROOT set to an empty folder
#   make vice     start it in VICE from the disk image
#   make clean

CL65 ?= cl65
C1541 ?= c1541
IP65 = vendor/ip65
IP65LIB = $(IP65)/ip65/ip65_tcp.lib
DRIVERLIB = $(IP65)/drivers/ip65_c64.lib

SOURCES = src/main.c src/store.c src/http.c src/directory.c src/config.c src/crc32.c src/text.c \
          src/platform/c64/disk_cbm.c src/platform/c64/net_uci.c src/platform/c64/net_ip65.c \
          src/platform/c64/net_modem.c src/platform/c64/preview.c src/stacksize.s

.PHONY: all build run rebuild test check vice clean

all: build/we64.prg build/we64.d64

$(IP65LIB):
	$(MAKE) -C $(IP65)/ip65 ip65_tcp.lib

$(DRIVERLIB):
	$(MAKE) -C $(IP65)/drivers ip65_c64.lib

build/we64.prg: $(SOURCES) src/*.h $(IP65LIB) $(DRIVERLIB)
	mkdir -p build
	$(CL65) -t c64 -O -I src -I $(IP65)/inc -m build/we64.map -o $@ $(SOURCES) $(IP65LIB) $(DRIVERLIB)

we-c64.prg: build/we64.prg
	cp build/we64.prg $@

build/we64.d64: build/we64.prg
	rm -f $@
	$(C1541) -format "we64,64" d64 $@ -write build/we64.prg we64 >/dev/null

# The tests, as the WarpEngine pipeline runs them: every test/*_test.c is a
# program built with the host compiler from src/ (main.c and platform/c64/
# left out) and test/support/, run with TEST_ROOT set to an empty folder.
CC ?= cc
TEST_SOURCES = $(shell find src -name '*.c' -not -path src/main.c -not -path 'src/app/*' \
                 -not -path 'src/platform/c64/*' | LC_ALL=C sort)
TEST_SUPPORT = $(shell find test/support -name '*.c' 2>/dev/null | LC_ALL=C sort)
ifeq ($(shell uname -s),Darwin)
GC_SECTIONS = -Wl,-dead_strip
else
GC_SECTIONS = -Wl,--gc-sections
endif
HOST_CFLAGS = -std=c99 -Wall -Wextra -Werror -O1 -DHOST_TEST -Isrc -Itest -ffunction-sections -fdata-sections \
              $(GC_SECTIONS)

test:
	@set -e; rm -rf build/test/host; mkdir -p build/test/host; \
	for t in $(wildcard test/*_test.c); do \
	  name=$$(basename $$t .c); echo "== $$name"; \
	  $(CC) $(HOST_CFLAGS) -o build/test/host/$$name $$t $(TEST_SUPPORT) $(TEST_SOURCES); \
	  mkdir build/test/host/$$name.root; TEST_ROOT=$(CURDIR)/build/test/host/$$name.root build/test/host/$$name; \
	done

check: test

vice: build/we64.d64
	x64sc -autostart build/we64.d64

clean:
	rm -rf build we-c64.prg
	$(MAKE) -C $(IP65)/ip65 clean
	$(MAKE) -C $(IP65)/drivers clean

# The WarpEngine template's shared targets (the Toolbox's tasks call them).
build: all

run: vice

rebuild: clean
	$(MAKE) build
