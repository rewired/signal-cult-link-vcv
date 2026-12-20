SOURCES += src/settings.cpp src/crypto.cpp src/clock.cpp src/network.cpp src/plugin.cpp
SC_KIT_DIR ?= shared/kit
FLAGS += -Idep/link/include -Idep/link/modules/asio-standalone/include
EXTRA_CXXFLAGS += -std=gnu++20 -fno-char8_t -fno-fast-math
include $(RACK_DIR)/arch.mk
ifdef ARCH_WIN
LINK_PLATFORM := -DLINK_PLATFORM_WINDOWS=1
FLAGS += -D_WIN32_WINNT=0x0A00
LINK_LIBS := -lws2_32 -liphlpapi -lcrypt32 -lbcrypt -lavrt
else
LINK_PLATFORM := -DLINK_PLATFORM_UNIX=1
ifdef ARCH_MAC
LINK_PLATFORM += -DLINK_PLATFORM_MACOSX=1
OPENSSL_DIR ?= $(shell brew --prefix openssl@3)
FLAGS += -I$(OPENSSL_DIR)/include
LINK_LIBS := $(OPENSSL_DIR)/lib/libcrypto.a -framework Security -framework CoreFoundation
OPENSSL_LICENSE := $(OPENSSL_DIR)/LICENSE.txt
else
LINK_PLATFORM += -DLINK_PLATFORM_LINUX=1
FLAGS += $(shell pkg-config --cflags libsecret-1)
LINK_LIBS := $(shell pkg-config --libs libsecret-1) -Wl,--exclude-libs,libcrypto.a -l:libcrypto.a -ldl -latomic -pthread
OPENSSL_LICENSE := /usr/share/doc/libssl-dev/copyright /usr/share/common-licenses/Apache-2.0
endif
DISTRIBUTABLES += build/OpenSSL-license.txt
dist: build/OpenSSL-license.txt
build/OpenSSL-license.txt: $(OPENSSL_LICENSE) Makefile
	@mkdir -p build
	cat $(OPENSSL_LICENSE) > $@.tmp
	grep -q "END OF TERMS AND CONDITIONS" $@.tmp
	mv $@.tmp $@
endif
LDFLAGS += $(LINK_LIBS)
include $(SC_KIT_DIR)/mk/signal-cult.mk
include $(RACK_DIR)/plugin.mk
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

.PHONY: manual
manual:
	python -X utf8 $(SC_KIT_DIR)/docs/build_manual.py --config docs/manual.json --offline "Signal Cult Link.html"

.PHONY: test-native
test-native: registry settings-test handshake probes
	./build/poly.exe
	./build/pair.exe
	./build/multi.exe
	./build/transport.exe

.PHONY: lan16
lan16: manual
	python -X utf8 patches/LAN16/package.py
