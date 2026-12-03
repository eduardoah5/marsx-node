# Standalone ML-DSA-65 verifier. Not part of the node build.
# Invoke with `make` from this directory (GNU make reads GNUmakefile first).
# The repository .gitignore ignores files named Makefile, so this file is
# named GNUmakefile on purpose.

CC      ?= gcc
CFLAGS  ?= -O2
WARN    := -std=c99 -Wall -Wextra -Wpedantic -Werror -Werror=unused-result \
           -Wmissing-prototypes -Wshadow -Wpointer-arith -Wredundant-decls \
           -Wconversion -Wsign-conversion -Wno-long-long -Wno-unknown-pragmas \
           -Wno-unused-command-line-argument
CPPFLAGS := -Iinclude -Isrc -Itests -Ithird_party/mldsa-native \
            -DMLD_CONFIG_FILE='"mldsa65_config.h"' \
            -DMLD_CONFIG_PARAMETER_SET=65
LDFLAGS ?=

BUILD   := build
LIB     := $(BUILD)/libmldsa65_verify.a
TESTBIN := $(BUILD)/test_mldsa65_verify

.PHONY: all lib test test-asan clean check-vectors

all: lib $(TESTBIN)

lib: $(LIB)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/mldsa65_verify.o: src/mldsa65_verify.c include/mldsa65_verify.h src/mldsa65_config.h | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) $(CPPFLAGS) \
	  -DMLD_CONFIG_NO_KEYPAIR_API -DMLD_CONFIG_NO_SIGN_API \
	  -c src/mldsa65_verify.c -o $@

$(BUILD)/mldsa65_test_keys.o: tests/mldsa65_test_keys.c tests/mldsa65_test_keys.h src/mldsa65_config.h | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) $(CPPFLAGS) \
	  -DMLD_CONFIG_NO_SIGN_API -DMLD_CONFIG_NO_VERIFY_API \
	  -c tests/mldsa65_test_keys.c -o $@

$(BUILD)/test_mldsa65_verify.o: tests/test_mldsa65_verify.c include/mldsa65_verify.h tests/mldsa65_test_keys.h | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) $(CPPFLAGS) -c tests/test_mldsa65_verify.c -o $@

$(LIB): $(BUILD)/mldsa65_verify.o
	ar rcs $@ $^

$(TESTBIN): $(BUILD)/test_mldsa65_verify.o $(BUILD)/mldsa65_test_keys.o $(LIB)
	$(CC) $(CFLAGS) -o $@ $(BUILD)/test_mldsa65_verify.o $(BUILD)/mldsa65_test_keys.o $(LIB) $(LDFLAGS)

test: $(TESTBIN)
	nm -g --defined-only $(LIB) | grep -E ' (keypair|signature|sign_|pk_from_sk)$$' && exit 1 || true
	nm -g --defined-only $(LIB) | grep -q ' mldsa65_verify$$'
	./$(TESTBIN) testdata/mldsa65_acvp.vec

test-asan:
	$(MAKE) clean
	$(MAKE) test CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" LDFLAGS="-fsanitize=address,undefined"

check-vectors:
	python3 scripts/prepare_vectors.py
	git diff --exit-code -- testdata/mldsa65_acvp.vec testdata/PROVENANCE.md

clean:
	rm -rf $(BUILD)
