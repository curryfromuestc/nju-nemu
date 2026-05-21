/***************************************************************************************
* Copyright (c) 2014-2024 Zihao Yu, Nanjing University
*
* NEMU is licensed under Mulan PSL v2.
* You can use this software according to the terms and conditions of the Mulan PSL v2.
* You may obtain a copy of Mulan PSL v2 at:
*          http://license.coscl.org.cn/MulanPSL2
*
* THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
* EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
* MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
*
* See the Mulan PSL v2 for more details.
***************************************************************************************/

// =============================================================================
// NEMU-as-REF DiffTest API (C2b).
//
// When NEMU is built with CONFIG_TARGET_SHARE=y, this file is part of the
// `riscv32-nemu-interpreter-so` shared library that NPC dlopen()s. NPC then
// drives REF through these four entry points:
//
//   difftest_init(port)       set up NEMU state (mem + isa) — once per run
//   difftest_memcpy(...)      ship the program image (REF<-DUT) once at boot,
//                             also used by NPC to read REF memory if needed
//   difftest_regcpy(buf, dir) bulk copy CPU_state (NPC<->NEMU)
//   difftest_exec(n)          let REF step n instructions through cpu_exec()
//   difftest_raise_intr(NO)   PA3-only stub; left empty here
//
// CONFIG_DIFFTEST is *not* set in the REF .so build (defconfig leaves it off),
// so cpu_exec()->trace_and_difftest()->difftest_step() is compiled out and
// there is no risk of a REF->REF recursion when the host calls
// difftest_exec(1) below.
// =============================================================================

#include <isa.h>
#include <cpu/cpu.h>
#include <memory/paddr.h>
#include <difftest-def.h>
#include <string.h>

__EXPORT void difftest_memcpy(paddr_t addr, void *buf, size_t n, bool direction) {
  // direction == DIFFTEST_TO_REF: caller (DUT) hands REF a buffer to write
  //                               into REF's pmem at `addr`.
  // direction == DIFFTEST_TO_DUT: caller asks REF for the contents of pmem
  //                               in [addr, addr+n).
  // We trust addr/n are in-range: the host (NPC) only ships [RESET_VECTOR,
  // RESET_VECTOR + img_size) at boot, which is by construction inside pmem.
  uint8_t *host = guest_to_host(addr);
  if (direction == DIFFTEST_TO_REF) {
    memcpy(host, buf, n);
  } else {
    memcpy(buf, host, n);
  }
}

__EXPORT void difftest_regcpy(void *dut, bool direction) {
  // CPU_state for riscv32 = { gpr[16 if RVE else 32]; pc; mstatus; mtvec;
  //                           mepc; mcause; }
  // The REF .so is built with CONFIG_RVE=y (see configs/riscv32-nemu-share_*),
  // so gpr is 16 entries here and matches the NPC RV32E layout exactly. The
  // CSR tail is preserved so PA3 CSR difftest still works once we wire that
  // up; today's NPC just leaves those four words as 0 on the DUT side.
  CPU_state *peer = (CPU_state *)dut;
  if (direction == DIFFTEST_TO_REF) {
    memcpy(&cpu, peer, sizeof(CPU_state));
  } else {
    memcpy(peer, &cpu, sizeof(CPU_state));
  }
}

__EXPORT void difftest_exec(uint64_t n) {
  // cpu_exec() is the very same execution loop NEMU uses for `make run`. When
  // CONFIG_DIFFTEST is off (which it is in the REF .so build) the loop is
  // pure: it advances cpu.pc, updates gpr/CSR, touches paddr_{read,write},
  // and that is it. No device updates from MMIO are emitted from the REF
  // side either — NEMU's CONFIG_DEVICE is also disabled in the share
  // defconfig, see configs/riscv32-nemu-share_defconfig.
  cpu_exec(n);
}

__EXPORT void difftest_raise_intr(word_t NO) {
  // PA3 hook: future CTE/CSR difftest will pump simulated interrupts into
  // REF through this. Left empty until C5 needs it.
  (void)NO;
}

__EXPORT void difftest_init(int port) {
  // Mirror nemu's normal startup minus the user-facing monitor: bring up
  // pmem, then bring up the ISA (zeros gpr, sets pc=RESET_VECTOR, etc).
  (void)port;
  void init_mem();
  init_mem();
  init_isa();
}
