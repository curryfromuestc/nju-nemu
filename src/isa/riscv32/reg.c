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

#include <isa.h>
#include "local-include/reg.h"

const char *regs[] = {
  "$0", "ra", "sp", "gp", "tp", "t0", "t1", "t2",
  "s0", "s1", "a0", "a1", "a2", "a3", "a4", "a5",
  "a6", "a7", "s2", "s3", "s4", "s5", "s6", "s7",
  "s8", "s9", "s10", "s11", "t3", "t4", "t5", "t6"
};

void isa_reg_display() {
  int n = ARRLEN(regs);
  printf("%-4s " FMT_WORD "\n", "pc", cpu.pc);
  for (int i = 0; i < n; i++) {
    printf("%-4s " FMT_WORD "\n", regs[i], gpr(i));
  }
}

word_t isa_reg_str2val(const char *s, bool *success) {
  if (success != NULL) *success = false;
  if (s == NULL) return 0;
  /* Accept "pc" as a convenience even though it's not in `regs`. */
  if (strcmp(s, "pc") == 0) {
    if (success != NULL) *success = true;
    return cpu.pc;
  }
  int n = ARRLEN(regs);
  for (int i = 0; i < n; i++) {
    if (strcmp(s, regs[i]) == 0) {
      if (success != NULL) *success = true;
      return gpr(i);
    }
  }
  /* Also accept generic x0..x31 names, since users sometimes use them. */
  if (s[0] == 'x') {
    char *endp = NULL;
    long idx = strtol(s + 1, &endp, 10);
    if (endp != s + 1 && *endp == '\0' && idx >= 0 && idx < n) {
      if (success != NULL) *success = true;
      return gpr((int)idx);
    }
  }
  return 0;
}
