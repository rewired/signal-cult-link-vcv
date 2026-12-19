SOURCES += src/settings.cpp src/crypto.cpp src/clock.cpp src/network.cpp src/plugin.cpp
FLAGS += -Idep/link/include -Idep/link/modules/asio-standalone/include
EXTRA_CXXFLAGS += -std=gnu++20 -fno-char8_t -fno-fast-math
LDFLAGS += -lws2_32 -liphlpapi -lcrypt32 -lbcrypt
include $(RACK_DIR)/plugin.mk
build/src/clock.cpp.o: FLAGS += -DLINK_PLATFORM_WINDOWS=1 -DASIO_STANDALONE=1
FLAGS += -D_WIN32_WINNT=0x0A00 -O1 -g0
LDFLAGS += -lavrt

TEST_JANSSON ?= -ljansson
.PHONY: probes
probes: build/process.exe build/pair.exe build/transport.exe build/multi.exe build/handshake.exe
build/%.exe: tests/%.cpp build/src/crypto.cpp.o build/src/clock.cpp.o build/src/network.cpp.o
	g++ -std=c++17 $^ -lws2_32 -liphlpapi -lcrypt32 -lbcrypt $(TEST_JANSSON) -lavrt -o $@

.PHONY: settings-test
settings-test: build/settings.exe
	./build/settings.exe
build/settings.exe: tests/settings.cpp build/src/settings.cpp.o build/src/crypto.cpp.o
	$(CXX) -std=c++17 $^ -lws2_32 -lbcrypt -lcrypt32 $(TEST_JANSSON) -o $@

.PHONY: registry handshake
registry: build/registry.exe
	./build/registry.exe
build/registry.exe: tests/registry.cpp src/crypto.cpp src/crypto.hpp src/discovery.hpp src/engine.hpp src/transport.hpp
	@mkdir -p $(@D)
	$(CXX) -std=c++17 tests/registry.cpp src/crypto.cpp -lws2_32 -lbcrypt -o $@

handshake: build/handshake.exe
	./build/handshake.exe

DISTRIBUTABLES += res LICENSE README.md "Signal Cult Link.html" docs/Oxanium-OFL.txt
DISTRIBUTABLES += dep/link/LICENSE.md dep/link/GNU-GPL-v2.0.md
DISTRIBUTABLES += dep/link/modules/asio-standalone/COPYING dep/link/modules/asio-standalone/LICENSE_1_0.txt
dist: manual

.PHONY: manual
manual:
	python -X utf8 docs/build.py
