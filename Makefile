SOURCES += src/settings.cpp src/crypto.cpp src/clock.cpp src/network.cpp src/plugin.cpp
SC_KIT_DIR ?= shared/kit
FLAGS += -Idep/link/include -Idep/link/modules/asio-standalone/include
EXTRA_CXXFLAGS += -std=gnu++20 -fno-char8_t -fno-fast-math
# Keep tracked submodules out of the SDK's cleandep directory.
DEP_LOCAL := .rack-deps
include $(RACK_DIR)/arch.mk
ifdef ARCH_WIN
LINK_PLATFORM := -DLINK_PLATFORM_WINDOWS=1
FLAGS += -D_WIN32_WINNT=0x0A00
# Ableton Link uses mixed-case Windows SDK names. MinGW on Linux stores
# these headers in lowercase. Keep the forwarding headers local to clock.cpp.
ifeq ($(shell uname -s),Linux)
WIN_HEADERS := $(DEP_LOCAL)/win-headers
build/src/clock.cpp.o: FLAGS += -I$(WIN_HEADERS)
build/src/clock.cpp.o: | $(WIN_HEADERS)/WS2tcpip.h $(WIN_HEADERS)/WinSock2.h $(WIN_HEADERS)/Windows.h
$(WIN_HEADERS)/%.h:
	@mkdir -p $(@D)
	@printf '#include_next <%s>\n' "$$(echo '$(@F)' | tr A-Z a-z)" > $@
endif
LINK_LIBS := -lws2_32 -liphlpapi -lcrypt32 -lbcrypt -lavrt
else
LINK_PLATFORM := -DLINK_PLATFORM_UNIX=1
OPENSSL_VERSION := 3.5.10
OPENSSL_SHA256 := 809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
OPENSSL_DIR := $(abspath $(DEP_LOCAL))/$(ARCH_NAME)/openssl-$(OPENSSL_VERSION)
CRYPTO_LIB := $(OPENSSL_DIR)/libcrypto.a
FLAGS += -I$(OPENSSL_DIR)/include
ifdef ARCH_MAC
LINK_PLATFORM += -DLINK_PLATFORM_MACOSX=1
OPENSSL_TARGET := darwin64-$(if $(ARCH_ARM64),arm64,x86_64)-cc
OPENSSL_FLAGS := -mmacosx-version-min=11.0
LINK_LIBS := $(CRYPTO_LIB) -framework Security -framework CoreFoundation
else
LINK_PLATFORM += -DLINK_PLATFORM_LINUX=1
OPENSSL_TARGET := linux-x86_64
LINK_LIBS := -Wl,--exclude-libs,libcrypto.a $(CRYPTO_LIB) -ldl -latomic -pthread
endif

# Build for the target compiler, never against the cross-build host's libraries.
# Do not inherit the plugin's linker flags or Rack SDK make overrides.
$(CRYPTO_LIB): Makefile
	@mkdir -p $(@D)
	curl -fsSL --retry 3 https://github.com/openssl/openssl/releases/download/openssl-$(OPENSSL_VERSION)/openssl-$(OPENSSL_VERSION).tar.gz -o $(@D)/source.tar.gz
	echo "$(OPENSSL_SHA256)  $(@D)/source.tar.gz" | shasum -a 256 -c -
	tar -xzf $(@D)/source.tar.gz --strip-components=1 -C $(@D)
	cd $(@D) && env -u CFLAGS -u CXXFLAGS -u LDFLAGS CC="$(CC)" AR="$(SC_AR)" RANLIB="$(SC_RANLIB)" ./Configure $(OPENSSL_TARGET) no-shared no-tests no-module no-autoload-config -fPIC $(OPENSSL_FLAGS)
	cd $(@D) && env -u MAKEFLAGS -u MAKEOVERRIDES -u LDFLAGS make -j3 build_libs

SC_PREFIX := $(patsubst %gcc,%,$(filter %gcc,$(CC)))$(patsubst %clang,%,$(filter %clang,$(CC)))
SC_AR := $(SC_PREFIX)ar
SC_RANLIB := $(SC_PREFIX)ranlib
dep: $(CRYPTO_LIB)
build/src/crypto.cpp.o build/registry.exe: | $(CRYPTO_LIB)
DISTRIBUTABLES += OpenSSL-license.txt
dist: OpenSSL-license.txt
OpenSSL-license.txt: $(CRYPTO_LIB)
	grep -q "END OF TERMS AND CONDITIONS" $(OPENSSL_DIR)/LICENSE.txt
	cp $(OPENSSL_DIR)/LICENSE.txt $@
endif
LDFLAGS += $(LINK_LIBS)
include $(SC_KIT_DIR)/mk/signal-cult.mk
include $(RACK_DIR)/plugin.mk
ASIO_HEADER := dep/link/modules/asio-standalone/include/asio.hpp
$(ASIO_HEADER):
	git submodule update --init --recursive dep/link
	test -s $@
dep: $(ASIO_HEADER)
build/src/clock.cpp.o: | $(ASIO_HEADER)
build/src/clock.cpp.o: FLAGS += $(LINK_PLATFORM) -DASIO_STANDALONE=1
FLAGS += -O1 -g0

TEST_JANSSON ?= -ljansson
.PHONY: probes
probes: build/poly.exe build/process.exe build/pair.exe build/transport.exe build/multi.exe build/handshake.exe
build/%.exe: tests/%.cpp build/src/crypto.cpp.o build/src/clock.cpp.o build/src/network.cpp.o
	$(CXX) -std=c++17 $^ $(LINK_LIBS) $(TEST_JANSSON) -o $@

# Local Rack DSP probe. Put the installed Rack runtime on PATH before running.
build/rack-poly.exe: tests/rack-poly.cpp build/src/crypto.cpp.o build/src/clock.cpp.o build/src/network.cpp.o build/src/settings.cpp.o build/src/plugin.cpp.o
	$(CXX) -std=gnu++17 -D_USE_MATH_DEFINES -I$(RACK_DIR)/include -I$(RACK_DIR)/dep/include $(filter-out build/src/plugin.cpp.o,$^) -L$(RACK_DIR) -lRack -lws2_32 -liphlpapi -lcrypt32 -lbcrypt -lavrt -o $@

.PHONY: settings-test
settings-test: build/settings.exe
	./build/settings.exe
build/settings.exe: tests/settings.cpp build/src/settings.cpp.o build/src/crypto.cpp.o
	$(CXX) -std=c++17 $^ $(LINK_LIBS) $(TEST_JANSSON) -o $@

.PHONY: registry handshake
registry: build/registry.exe
	./build/registry.exe
build/registry.exe: tests/registry.cpp src/crypto.cpp src/crypto.hpp src/discovery.hpp src/engine.hpp src/transport.hpp
	@mkdir -p $(@D)
	$(CXX) -std=c++17 tests/registry.cpp src/crypto.cpp $(FLAGS) $(LINK_LIBS) -o $@

handshake: build/handshake.exe
	./build/handshake.exe

DISTRIBUTABLES += res LICENSE NOTICES.md README.md "Signal Cult Link.html" $(SC_KIT_DIR)/assets/brand/Oxanium-OFL.txt
DISTRIBUTABLES += dep/link/LICENSE.md dep/link/GNU-GPL-v2.0.md
DISTRIBUTABLES += dep/link/modules/asio-standalone/COPYING dep/link/modules/asio-standalone/LICENSE_1_0.txt
dist: manual

SC_PYTHON ?= $(if $(shell command -v python3 2>/dev/null),python3,python)
.PHONY: manual
manual:
	$(SC_PYTHON) -X utf8 $(SC_KIT_DIR)/docs/build_manual.py --config docs/manual.json --offline "Signal Cult Link.html"

.PHONY: test-native
test-native: registry settings-test handshake probes
	./build/poly.exe
	./build/pair.exe
	./build/multi.exe
	./build/transport.exe

.PHONY: lan16
lan16: manual
	$(SC_PYTHON) -X utf8 patches/LAN16/package.py
