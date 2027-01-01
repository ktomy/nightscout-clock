# Compiles the TC002's firmware and launcher; scripts/tc002/build.sh calls it with these variables:
#   CROSS     the toolchain's prefix, KIND  debug or release, OUT  the output directory,
#   JSON      ArduinoJson's headers, MBEDTLS  Mbed TLS's directory

FLAGS := -std=c++17 -Os -g0 -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -ffunction-sections \
	-fdata-sections -fvisibility=hidden -Wall -Wno-psabi -Werror=suggest-override -pthread -MMD -MP
LINK := -static-libstdc++ -static-libgcc -pthread -Wl,--gc-sections -s
DEFINES := -DMATRIX_WIDTH=52 -DMATRIX_HEIGHT=16 -DFIRMWARE_FAMILY='"TC002"' -D_GNU_SOURCE
ifeq ($(KIND),debug)
DEFINES += -DDEBUG -DDEBUG_MEMORY
endif

SOURCES := $(filter-out src/faces/32x8/% src/platform/tc001/% src/platform/tc002/Launcher.cpp, \
	$(shell find src -name '*.cpp'))
LAUNCHER := $(addprefix src/platform/tc002/,Launcher.cpp Files.cpp Processes.cpp Slots.cpp)
WEB := data/tc002/index.html.gz data/tc002/clockemu.js.gz data/favicon.ico.gz data/tzdata.json.gz \
	data/hotspot-detect.html data/config_initial.json data/config_tc002.json

TLS := $(wildcard $(MBEDTLS)/library/*.c)
TLS_FLAGS := -isystem $(MBEDTLS)/include -DMBEDTLS_USER_CONFIG_FILE='"$(CURDIR)/src/platform/tc002/MbedTlsConfig.h"'

OBJECTS := $(SOURCES:%.cpp=$(OUT)/obj/%.o)
LAUNCHER_OBJECTS := $(LAUNCHER:%.cpp=$(OUT)/pic/%.o)
TLS_OBJECTS := $(TLS:$(MBEDTLS)/library/%.c=$(OUT)/mbedtls/%.o)

all: $(OUT)/nsclock $(OUT)/libzkgui.so

$(OUT)/nsclock: $(OBJECTS) $(TLS_OBJECTS)
	$(CROSS)g++ $(LINK) -o $@ $^ -ldl

$(OUT)/libzkgui.so: $(LAUNCHER_OBJECTS)
	$(CROSS)g++ $(LINK) -shared -Wl,--exclude-libs,ALL -o $@ $^ -ldl

$(OUT)/obj/%.o: %.cpp scripts/tc002/Makefile
	@mkdir -p $(@D)
	$(CROSS)g++ $(FLAGS) $(DEFINES) -Isrc -isystem $(JSON) $(TLS_FLAGS) -Wa,-Idata -c -o $@ $<

$(OUT)/mbedtls/%.o: $(MBEDTLS)/library/%.c src/platform/tc002/MbedTlsConfig.h scripts/tc002/Makefile
	@mkdir -p $(@D)
	$(CROSS)gcc $(filter-out -std=c++17 -MMD -MP -Wall -Werror=suggest-override,$(FLAGS)) $(TLS_FLAGS) -I$(MBEDTLS)/library -c -o $@ $<

$(OUT)/pic/%.o: %.cpp scripts/tc002/Makefile
	@mkdir -p $(@D)
	$(CROSS)g++ $(FLAGS) -fPIC $(DEFINES) -Isrc -c -o $@ $<

$(addprefix $(OUT)/obj/src/platform/tc002/,EmbeddedFiles.o ConfigStore.o): $(WEB)

-include $(OBJECTS:.o=.d) $(LAUNCHER_OBJECTS:.o=.d)
