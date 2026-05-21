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

#ifndef __CPU_FTRACE_H__
#define __CPU_FTRACE_H__

#include <common.h>

#ifdef CONFIG_FTRACE
void init_ftrace(const char *elf_file);
void ftrace_jal(vaddr_t pc, int rd, vaddr_t target);
void ftrace_jalr(vaddr_t pc, int rd, int rs1, vaddr_t target);
#else
static inline void init_ftrace(const char *elf_file) { (void)elf_file; }
static inline void ftrace_jal(vaddr_t pc, int rd, vaddr_t target) {
  (void)pc; (void)rd; (void)target;
}
static inline void ftrace_jalr(vaddr_t pc, int rd, int rs1, vaddr_t target) {
  (void)pc; (void)rd; (void)rs1; (void)target;
}
#endif

#endif
