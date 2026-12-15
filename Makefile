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
# -lm: matematik kutuphanesi. macOS'ta libSystem icinde oldugu icin
# kendiliginden baglanir, Linux'ta acikca verilmesi gerekir; aksi halde
# sqrtf/floorf gibi cagrilar "undefined reference" ile duser.
LDFLAGS  := $(SAN) -lm

# Baslik bagimliligi: derleyici her .o yaninda bir .d dosyasi uretir ve
# asagida include edilir. Bunsuz model_data.h gibi URETILEN basliklar
# degistiginde make yeniden derlemez ve testler eski modeli dogrular.
DEPFLAGS := -MMD -MP

BUILD    := build
UNITY_C  := test/unity/unity.c
CORE_SRC := $(wildcard core/src/*.c)
# Gorev mantiginin platformdan bagimsiz kismi da host'ta test edilir.
TASK_SRC := firmware/src/tasks/task_logic.c
TEST_SRC := $(wildcard test/test_*.c)
BINS     := $(patsubst test/%.c,$(BUILD)/%,$(TEST_SRC))

CORE_OBJ := $(patsubst core/src/%.c,$(BUILD)/core_%.o,$(CORE_SRC))
TASK_OBJ := $(BUILD)/task_logic.o
LIB_OBJ  := $(CORE_OBJ) $(TASK_OBJ) $(BUILD)/unity.o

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

# Unity ucuncu parti koddur: kendi uyari politikamiz ona dayatilmaz (-w).
$(BUILD)/unity.o: $(UNITY_C) | $(BUILD)
	@$(CC) $(CSTD) -w $(SAN) $(DBG) $(INCLUDES) $(DEPFLAGS) -c $< -o $@

$(BUILD)/core_%.o: core/src/%.c | $(BUILD)
	@$(CC) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/task_logic.o: firmware/src/tasks/task_logic.c | $(BUILD)
	@$(CC) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/test_%.o: test/test_%.c | $(BUILD)
	@$(CC) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/test_%: $(BUILD)/test_%.o $(LIB_OBJ)
	@$(CC) $^ -o $@ $(LDFLAGS)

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
$(BUILD)/vad_sim.o: sim/vad_sim.c | $(BUILD)
	@$(CC) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/vad_sim: $(BUILD)/vad_sim.o $(CORE_OBJ)
	@$(CC) $^ -o $@ $(LDFLAGS)

sim: $(BUILD)/vad_sim
	@./$(BUILD)/vad_sim $(SIM_ARGS) sim/traces/*.csv

clean:
	@rm -rf $(BUILD)

# Uretilen bagimlilik dosyalari: basliklar degisince yeniden derlemeyi tetikler.
-include $(wildcard $(BUILD)/*.d)
