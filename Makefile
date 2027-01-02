# Zoliky/64 - Czech Rummy for the Commodore 64 / C64 Ultimate
#
# Targets:
#   make            build build/zoliky64.prg (Oscar64, C64 target)
#   make d64        create build/zoliky64.d64 with ZOLIKY64.PRG on it
#   make test       host unit tests + differential rules/AI tests against zoliky-95
#   make vice-test  scripted VICE integration tests (needs x64sc + c1541)
#                   VICE_FILTER=02_human_turn limits to matching scenarios;
#                   SKIP_SLOW=1 skips >50M-cycle scenarios; X64SC=x64 uses the
#                   faster non-cycle-exact emulator
#   make shots      capture scripted VICE screenshots into build/shots
#   make run        launch the PRG in VICE (x64sc)
#   make assets     regenerate src/c64/assets_data.c from tools/art/gen_assets.py
#   make clean      remove build/

OSCAR64 ?= $(shell if [ -x tools/oscar64-src/bin/oscar64 ]; then echo tools/oscar64-src/bin/oscar64; else echo oscar64; fi)
OSC_FLAGS ?= -tm=c64 -Os -Oo -Oz -xz

CC ?= cc
HOST_CFLAGS ?= -std=c99 -O2 -Wall -Wextra -Wno-unknown-pragmas
ASAN_CFLAGS ?= -std=c99 -O1 -g -Wall -Wextra -Wno-unknown-pragmas \
               -fsanitize=address,undefined -fno-omit-frame-pointer

X64SC  ?= x64sc
C1541  ?= c1541
VICE_FILTER ?=

BUILD   := build
PRG     := $(BUILD)/zoliky64.prg
D64     := $(BUILD)/zoliky64.d64
SHOTS   := $(BUILD)/shots

GAME_SRCS := src/game/cards.c src/game/text.c src/game/rules.c src/game/engine.c src/game/ai.c \
             src/game/session.c src/game/view.c
C64_SRCS  := src/c64/random.c src/c64/gfx.c src/c64/cards_render.c src/c64/input.c \
             src/c64/sound.c src/c64/music_blob.c src/c64/iec.c src/c64/storage.c \
             src/c64/ui.c src/c64/ui_art.c src/c64/ui_title.c src/c64/ui_game.c \
             src/c64/ui_game_render.c src/c64/ui_help.c src/c64/ui_menu.c \
             src/c64/ui_settings.c src/c64/ui_hof.c src/c64/ui_diag.c src/c64/ui_over.c \
             src/c64/assets_data.c
PROD_SRCS := src/main.c $(GAME_SRCS) $(C64_SRCS)
HEADERS   := $(wildcard src/game/*.h src/c64/*.h)

.PHONY: all d64 test core-test vice-test shots run assets clean check-map check-parity ai-battle play

all: $(PRG)

$(BUILD):
	mkdir -p $(BUILD)

$(PRG): $(PROD_SRCS) $(HEADERS) | $(BUILD)
	$(OSCAR64) $(OSC_FLAGS) -o=$(PRG) $(PROD_SRCS)
	@python3 tools/check_map.py $(BUILD)/zoliky64.map $(BUILD)/zoliky64.asm || { rm -f $(PRG); exit 1; }
	@ls -l $(PRG)

# Check an existing production map/asm pair without rebuilding.
check-map: $(PRG)
	@python3 tools/check_map.py $(BUILD)/zoliky64.map $(BUILD)/zoliky64.asm

# Production and scripted test builds must declare the same memory regions,
# soft stack size, sources and compiler flags.
check-parity:
	@python3 tools/check_parity.py

# 35-track D64 with the PRG on it; the game stores ZOLIKY.CFG and ZOLIKY.SAV
# next to it on drive 8. Rebuilding preserves an existing CFG/SAV pair.
d64: $(PRG)
	@if [ -f $(D64) ]; then \
	  rm -f $(BUILD)/zoliky.cfg $(BUILD)/zoliky.sav; \
	  $(C1541) $(D64) -read zoliky.cfg $(BUILD)/zoliky.cfg >/dev/null 2>&1 || true; \
	  $(C1541) $(D64) -read zoliky.sav $(BUILD)/zoliky.sav >/dev/null 2>&1 || true; \
	fi
	rm -f $(D64)
	$(C1541) -format "zoliky64,64" d64 $(D64)
	$(C1541) $(D64) -write $(PRG) zoliky64.prg
	@if [ -f $(BUILD)/zoliky.cfg ]; then $(C1541) $(D64) -write $(BUILD)/zoliky.cfg zoliky.cfg >/dev/null 2>&1 || true; fi
	@if [ -f $(BUILD)/zoliky.sav ]; then $(C1541) $(D64) -write $(BUILD)/zoliky.sav zoliky.sav >/dev/null 2>&1 || true; fi
	@rm -f $(BUILD)/zoliky.cfg $(BUILD)/zoliky.sav
	@echo "created $(D64)"

# ---------------------------------------------------------------------------
# Host tests (same engine/AI sources as the C64 build)
# ---------------------------------------------------------------------------
$(BUILD)/host_tests: tests/host/test_engine.c $(GAME_SRCS) $(HEADERS) | $(BUILD)
	$(CC) $(HOST_CFLAGS) -o $@ $(filter %.c,$^)

$(BUILD)/diff_ai: tests/host/diff_ai.c $(GAME_SRCS) $(HEADERS) | $(BUILD)
	$(CC) $(HOST_CFLAGS) -o $@ $(filter %.c,$^)

$(BUILD)/diff_rules: tests/host/diff_rules.c $(GAME_SRCS) $(HEADERS) | $(BUILD)
	$(CC) $(HOST_CFLAGS) -o $@ $(filter %.c,$^)

# Bounded UI string builder + card name formatting tests under ASan/UBSan
$(BUILD)/ui_text_tests: tests/host/test_ui_text.c src/game/text.c src/game/text.h \
                         src/game/cards.c src/game/cards.h src/c64/assets.h | $(BUILD)
	$(CC) $(ASAN_CFLAGS) -o $@ $(filter %.c,$^)

# Fast C-only core logic property tests (exhaustive rules/organizer, CPU regression)
$(BUILD)/core_tests: tests/host/test_core.c tests/host/meld_invariants.h $(GAME_SRCS) $(HEADERS) | $(BUILD)
	$(CC) $(ASAN_CFLAGS) -o $@ $(filter %.c,$^)

# Fast host-only AI battle test (full games through the real engine).
$(BUILD)/ai_battle: tests/host/ai_battle.c $(GAME_SRCS) $(HEADERS) | $(BUILD)
	$(CC) $(HOST_CFLAGS) -o $@ $(filter %.c,$^)

# Host text harness: drives the platform-neutral session and prints a 40-column
# text view for golden replay (--script) or interactive play (--play).
$(BUILD)/session_harness: tests/host/session_harness.c $(GAME_SRCS) $(HEADERS) | $(BUILD)
	$(CC) $(HOST_CFLAGS) -o $@ $(filter %.c,$^)

# Session invariant, change-bit oracle and random key fuzz tests under ASan/UBSan
$(BUILD)/session_tests: tests/host/test_session.c tests/host/meld_invariants.h $(GAME_SRCS) $(HEADERS) | $(BUILD)
	$(CC) $(ASAN_CFLAGS) -o $@ $(filter %.c,$^)

play: $(BUILD)/session_harness
	./$(BUILD)/session_harness --play

BATTLE_GAMES ?= 2000

ai-battle: $(BUILD)/ai_battle
	./$(BUILD)/ai_battle --games $(BATTLE_GAMES) --cpu hard --human hard

test: check-map check-parity $(BUILD)/host_tests $(BUILD)/core_tests $(BUILD)/diff_ai $(BUILD)/diff_rules $(BUILD)/ui_text_tests $(BUILD)/ai_battle $(BUILD)/session_harness $(BUILD)/session_tests
	./$(BUILD)/host_tests
	./$(BUILD)/core_tests
	./$(BUILD)/ui_text_tests
	./$(BUILD)/session_tests
	./$(BUILD)/session_harness --script tests/host/data/session_turn.in --check tests/host/data/session_turn.txt
	./$(BUILD)/session_harness --script tests/host/data/session_meld.in --check tests/host/data/session_meld.txt
	./$(BUILD)/session_harness --script tests/host/data/session_toprow.in --check tests/host/data/session_toprow.txt
	./$(BUILD)/session_harness --script tests/host/data/session_round.in --check tests/host/data/session_round.txt
	./$(BUILD)/session_harness --script tests/host/data/session_joker.in --check tests/host/data/session_joker.txt
	./$(BUILD)/session_harness --script tests/host/data/session_sort.in --check tests/host/data/session_sort.txt
	./$(BUILD)/session_harness --script tests/host/data/session_focusjump.in --check tests/host/data/session_focusjump.txt
	./$(BUILD)/session_harness --script tests/host/data/session_nav.in --check tests/host/data/session_nav.txt
	./$(BUILD)/diff_ai tests/host/data/ai_cases.txt
	./$(BUILD)/diff_rules tests/host/data/rules_cases.txt
	./$(BUILD)/ai_battle --games 200 --cpu hard --human hard

# Core logic only: fastest host C checks (no UI/VICE)
core-test: $(BUILD)/host_tests $(BUILD)/core_tests $(BUILD)/diff_rules $(BUILD)/diff_ai $(BUILD)/ai_battle
	./$(BUILD)/host_tests
	./$(BUILD)/core_tests
	./$(BUILD)/diff_rules tests/host/data/rules_cases.txt
	./$(BUILD)/diff_ai tests/host/data/ai_cases.txt
	./$(BUILD)/ai_battle --games 200 --cpu hard --human hard

# ---------------------------------------------------------------------------
# Scripted VICE integration tests: drives the real C64 binary with injected
# input events (tests/vice/script_main.c) and checks screenshots/disk files.
# ---------------------------------------------------------------------------
vice-test: $(PRG)
	tests/vice/run_scenarios.sh test $(VICE_FILTER)

shots: $(PRG)
	tests/vice/run_scenarios.sh shots $(VICE_FILTER)

run: $(PRG)
	@[ -f $(D64) ] || $(MAKE) d64
	$(X64SC) -autostartprgmode 1 -autostart $(PRG) -8 $(D64)

assets:
	python3 tools/art/gen_assets.py

clean:
	rm -rf $(BUILD)
