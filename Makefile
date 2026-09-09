# Titresim Anomali Dedektoru - macOS host test kosucusu
# GNU Make 3.81 (Xcode ile gelen surum) ile uyumludur.

CC        ?= clang
UNITY_VER := v2.6.0

CSTD     := -std=c99
WARN     := -Wall -Wextra -Werror -Wshadow -Wconversion -Wpedantic
SAN      := -fsanitize=address,undefined -fno-omit-frame-pointer
DBG      := -g -O1
INCLUDES := -Icore/inc -Itest/unity -Itest/support -Ifirmware/src/model -Ifirmware/src/tasks
CFLAGS   := $(CSTD) $(WARN) $(SAN) $(DBG) $(INCLUDES)
LDFLAGS  := $(SAN)

BUILD    := build
UNITY_C  := test/unity/unity.c
CORE_SRC := $(wildcard core/src/*.c)
# Gorev mantiginin platformdan bagimsiz kismi da host'ta test edilir.
TASK_SRC := firmware/src/tasks/task_logic.c
TEST_SRC := $(wildcard test/test_*.c)
BINS     := $(patsubst test/%.c,$(BUILD)/%,$(TEST_SRC))

.PHONY: all test clean fetch-unity check-unity sim

all: test

## Unity'yi repoya vendor'lar (test/unity/). Bir kez calistirilir.
fetch-unity:
	@mkdir -p test/unity
	@base=https://raw.githubusercontent.com/ThrowTheSwitch/Unity/$(UNITY_VER); \
	for f in src/unity.c src/unity.h src/unity_internals.h LICENSE.txt; do \
	  echo "  indiriliyor: $$f"; \
	  curl -fsSL "$$base/$$f" -o "test/unity/`basename $$f`" || exit 1; \
	done
	@echo "Unity $(UNITY_VER) test/unity/ altina kuruldu."

check-unity:
	@test -f $(UNITY_C) || { \
	  echo ""; \
	  echo "  HATA: Unity bulunamadi ($(UNITY_C))"; \
	  echo "  Cozum:  make fetch-unity"; \
	  echo ""; exit 1; }

$(BUILD):
	@mkdir -p $(BUILD)

# Unity uctuncu parti koddur: kendi uyari politikamizi ona dayatmiyoruz (-w).
$(BUILD)/unity.o: $(UNITY_C) | $(BUILD)
	@$(CC) $(CSTD) -w $(SAN) $(DBG) $(INCLUDES) -c $< -o $@

$(BUILD)/test_%: test/test_%.c $(CORE_SRC) $(TASK_SRC) $(BUILD)/unity.o | $(BUILD)
	@$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

## Tum test binary'lerini derler ve kosar; biri bile duserse exit kodu 1.
test: check-unity $(BINS)
	@fail=0; \
	for t in $(BINS); do \
	  echo "=== $$t ==="; \
	  ./$$t || fail=1; \
	  echo ""; \
	done; \
	if [ $$fail -ne 0 ]; then echo "SONUC: KIRMIZI"; else echo "SONUC: YESIL"; fi; \
	exit $$fail

## Uctan uca simulator: gercek core/ kodunu iz dosyalari uzerinde kosar.
$(BUILD)/vad_sim: sim/vad_sim.c $(CORE_SRC) | $(BUILD)
	@$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

sim: $(BUILD)/vad_sim
	@./$(BUILD)/vad_sim $(SIM_ARGS) sim/traces/*.csv

clean:
	@rm -rf $(BUILD)
