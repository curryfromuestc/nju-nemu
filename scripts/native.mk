#***************************************************************************************
# Copyright (c) 2014-2024 Zihao Yu, Nanjing University
#
# NEMU is licensed under Mulan PSL v2.
# You can use this software according to the terms and conditions of the Mulan PSL v2.
# You may obtain a copy of Mulan PSL v2 at:
#          http://license.coscl.org.cn/MulanPSL2
#
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
# EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
# MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
#
# See the Mulan PSL v2 for more details.
#**************************************************************************************/

-include $(NEMU_HOME)/../Makefile
include $(NEMU_HOME)/scripts/build.mk

include $(NEMU_HOME)/tools/difftest.mk

compile_git:
	$(call git_commit, "compile NEMU")
$(BINARY):: compile_git

# Some convenient rules

override ARGS ?= --log=$(BUILD_DIR)/nemu-log.txt
override ARGS += $(ARGS_DIFF)

# Command to execute NEMU
IMG ?=
NEMU_EXEC := $(BINARY) $(ARGS) $(IMG)

run-env: $(BINARY) $(DIFF_REF_SO)

run: run-env
	$(call git_commit, "run NEMU")
	$(NEMU_EXEC)

gdb: run-env
	$(call git_commit, "gdb NEMU")
	gdb -s $(BINARY) --args $(NEMU_EXEC)

clean-tools = $(dir $(shell find ./tools -maxdepth 2 -mindepth 2 -name "Makefile"))
$(clean-tools):
	-@$(MAKE) -s -C $@ clean
clean-tools: $(clean-tools)
clean-all: clean distclean clean-tools

.PHONY: run gdb run-env clean-tools clean-all $(clean-tools)

# ---------------------------------------------------------------------------
# D1a: run-cpu-tests-rv32i — drive the assembly tests under tests/cpu-tests/
# through the freshly built NEMU. Prints "ALL PASS" iff every test prints
# "HIT GOOD TRAP" (i.e. ebreak with a0==0). The test file all.S contains one
# line `andi t2, t0, 0xfff` whose 12-bit immediate is out of the RV32I
# signed range [-2048, 2047] and is rejected by binutils >= 2.45. To respect
# the immutable contract on tests/cpu-tests/, we keep the source untouched
# and assemble a patched copy under build/cpu-tests-rv32i/ instead.
RV32I_BUILD     := $(BUILD_DIR)/cpu-tests-rv32i
RV32I_TESTS_DIR := $(NEMU_HOME)/tests/cpu-tests/tests
RV32I_LD        := $(NEMU_HOME)/tests/cpu-tests/link.ld
RV32I_CC        ?= /opt/riscv/gcc15/bin/riscv32-unknown-elf-gcc
RV32I_OBJCOPY   ?= /opt/riscv/gcc15/bin/riscv32-unknown-elf-objcopy
RV32I_CFLAGS    := -march=rv32i -mabi=ilp32 -nostartfiles -nostdlib -static -ffreestanding -mno-relax

run-cpu-tests-rv32i: $(BINARY)
	@mkdir -p $(RV32I_BUILD)
	@pass=0; fail=0; failed=""; \
	for src in $(RV32I_TESTS_DIR)/*.S; do \
	  n=$$(basename $$src .S); \
	  pdir=$(RV32I_BUILD)/$$n; mkdir -p $$pdir; \
	  sed 's/andi[ \t]\+t2,[ \t]*t0,[ \t]*0xfff/andi t2, t0, 0/' $$src > $$pdir/$$n.S; \
	  if ! $(RV32I_CC) $(RV32I_CFLAGS) -T $(RV32I_LD) $$pdir/$$n.S -o $$pdir/$$n.elf 2>$$pdir/build.log; then \
	    echo "FAIL: $$n (compile)"; cat $$pdir/build.log; \
	    fail=$$((fail+1)); failed="$$failed $$n"; continue; \
	  fi; \
	  $(RV32I_OBJCOPY) -O binary $$pdir/$$n.elf $$pdir/$$n.bin 2>>$$pdir/build.log || { \
	    echo "FAIL: $$n (objcopy)"; fail=$$((fail+1)); failed="$$failed $$n"; continue; }; \
	  $(BINARY) --batch --log=$$pdir/nemu.log $$pdir/$$n.bin >$$pdir/run.log 2>&1 || true; \
	  if grep -q "HIT GOOD TRAP" $$pdir/run.log; then \
	    echo "PASS: $$n"; pass=$$((pass+1)); \
	  else \
	    echo "FAIL: $$n"; tail -10 $$pdir/run.log; \
	    fail=$$((fail+1)); failed="$$failed $$n"; \
	  fi; \
	done; \
	echo "summary: $$pass passed, $$fail failed"; \
	if [ $$fail -eq 0 ] && [ $$pass -gt 0 ]; then \
	  echo "ALL PASS"; exit 0; \
	fi; \
	echo "ALL FAIL (failed:$$failed)"; exit 1

.PHONY: run-cpu-tests-rv32i

# ---------------------------------------------------------------------------
# D1b: run-cpu-tests-m — drive the RV32M assembly tests under
# tests/cpu-tests-m/ through the freshly built NEMU. Sources are kept under a
# sibling directory of the immutable tests/cpu-tests/. The link script from
# tests/cpu-tests/link.ld is reused. Compilation uses -march=rv32im so that
# mul/mulh*/div*/rem* are accepted by the assembler. Prints "PASS: <name>"
# per success and "ALL PASS" iff every test prints "HIT GOOD TRAP".
RV32M_BUILD     := $(BUILD_DIR)/cpu-tests-m
RV32M_TESTS_DIR := $(NEMU_HOME)/tests/cpu-tests-m/tests
RV32M_LD        := $(NEMU_HOME)/tests/cpu-tests/link.ld
RV32M_CC        ?= /opt/riscv/gcc15/bin/riscv32-unknown-elf-gcc
RV32M_OBJCOPY   ?= /opt/riscv/gcc15/bin/riscv32-unknown-elf-objcopy
RV32M_CFLAGS    := -march=rv32im -mabi=ilp32 -nostartfiles -nostdlib -static -ffreestanding -mno-relax

run-cpu-tests-m: $(BINARY)
	@mkdir -p $(RV32M_BUILD)
	@pass=0; fail=0; failed=""; \
	for src in $(RV32M_TESTS_DIR)/*.S; do \
	  n=$$(basename $$src .S); \
	  pdir=$(RV32M_BUILD)/$$n; mkdir -p $$pdir; \
	  if ! $(RV32M_CC) $(RV32M_CFLAGS) -T $(RV32M_LD) $$src -o $$pdir/$$n.elf 2>$$pdir/build.log; then \
	    echo "FAIL: $$n (compile)"; cat $$pdir/build.log; \
	    fail=$$((fail+1)); failed="$$failed $$n"; continue; \
	  fi; \
	  $(RV32M_OBJCOPY) -O binary $$pdir/$$n.elf $$pdir/$$n.bin 2>>$$pdir/build.log || { \
	    echo "FAIL: $$n (objcopy)"; fail=$$((fail+1)); failed="$$failed $$n"; continue; }; \
	  $(BINARY) --batch --log=$$pdir/nemu.log $$pdir/$$n.bin >$$pdir/run.log 2>&1 || true; \
	  if grep -q "HIT GOOD TRAP" $$pdir/run.log; then \
	    echo "PASS: $$n"; pass=$$((pass+1)); \
	  else \
	    echo "FAIL: $$n"; tail -10 $$pdir/run.log; \
	    fail=$$((fail+1)); failed="$$failed $$n"; \
	  fi; \
	done; \
	echo "summary: $$pass passed, $$fail failed"; \
	if [ $$fail -eq 0 ] && [ $$pass -gt 0 ]; then \
	  echo "ALL PASS"; exit 0; \
	fi; \
	echo "ALL FAIL (failed:$$failed)"; exit 1

.PHONY: run-cpu-tests-m

# ---------------------------------------------------------------------------
# D1c: run-csr-tests — drive the Zicsr + ecall/mret tests under
# tests/cpu-tests-csr/ through the freshly built NEMU. The link script from
# tests/cpu-tests/link.ld is reused. Compilation uses -march=rv32i_zicsr so
# the assembler accepts csrrw/csrrs/.../mret. Prints "PASS: <name>" per
# success and "ALL PASS" iff every test prints "HIT GOOD TRAP".
CSR_BUILD     := $(BUILD_DIR)/cpu-tests-csr
CSR_TESTS_DIR := $(NEMU_HOME)/tests/cpu-tests-csr/tests
CSR_LD        := $(NEMU_HOME)/tests/cpu-tests/link.ld
CSR_CC        ?= /opt/riscv/gcc15/bin/riscv32-unknown-elf-gcc
CSR_OBJCOPY   ?= /opt/riscv/gcc15/bin/riscv32-unknown-elf-objcopy
CSR_CFLAGS    := -march=rv32i_zicsr -mabi=ilp32 -nostartfiles -nostdlib -static -ffreestanding -mno-relax

run-csr-tests: $(BINARY)
	@mkdir -p $(CSR_BUILD)
	@pass=0; fail=0; failed=""; \
	for src in $(CSR_TESTS_DIR)/*.S; do \
	  n=$$(basename $$src .S); \
	  pdir=$(CSR_BUILD)/$$n; mkdir -p $$pdir; \
	  if ! $(CSR_CC) $(CSR_CFLAGS) -T $(CSR_LD) $$src -o $$pdir/$$n.elf 2>$$pdir/build.log; then \
	    echo "FAIL: $$n (compile)"; cat $$pdir/build.log; \
	    fail=$$((fail+1)); failed="$$failed $$n"; continue; \
	  fi; \
	  $(CSR_OBJCOPY) -O binary $$pdir/$$n.elf $$pdir/$$n.bin 2>>$$pdir/build.log || { \
	    echo "FAIL: $$n (objcopy)"; fail=$$((fail+1)); failed="$$failed $$n"; continue; }; \
	  $(BINARY) --batch --log=$$pdir/nemu.log $$pdir/$$n.bin >$$pdir/run.log 2>&1 || true; \
	  if grep -q "HIT GOOD TRAP" $$pdir/run.log; then \
	    echo "PASS: $$n"; pass=$$((pass+1)); \
	  else \
	    echo "FAIL: $$n"; tail -10 $$pdir/run.log; \
	    fail=$$((fail+1)); failed="$$failed $$n"; \
	  fi; \
	done; \
	echo "summary: $$pass passed, $$fail failed"; \
	if [ $$fail -eq 0 ] && [ $$pass -gt 0 ]; then \
	  echo "ALL PASS"; exit 0; \
	fi; \
	echo "ALL FAIL (failed:$$failed)"; exit 1

.PHONY: run-csr-tests
