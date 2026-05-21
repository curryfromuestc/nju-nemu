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

// ftrace: parse the ELF symbol table once at boot and emit
//   "ftrace: pc=... [call|ret] depth -> name@addr"
// at every jal / jalr decoded by the interpreter.
//
// Compiled out entirely when CONFIG_FTRACE=n; nothing else in NEMU has to
// guard the calls below because the public API in <cpu/ftrace.h> uses
// IFDEF / static inlines.

#include <common.h>

#ifdef CONFIG_FTRACE

#include <elf.h>
#include <string.h>
#include <stdlib.h>
#include <utils.h>

typedef struct {
  char  *name;
  vaddr_t addr;
  size_t  size;
} FSym;

static FSym *symtab = NULL;
static int   nr_sym = 0;
static int   call_depth = 0;

static int sym_cmp(const void *a, const void *b) {
  vaddr_t aa = ((const FSym *)a)->addr;
  vaddr_t bb = ((const FSym *)b)->addr;
  if (aa < bb) return -1;
  if (aa > bb) return  1;
  return 0;
}

// Linear scan is fine: typical RT-Thread images have only a few hundred FUNC
// symbols; keep the code obviously correct over micro-optimised.
static const FSym *find_sym(vaddr_t addr) {
  for (int i = 0; i < nr_sym; i++) {
    if (addr >= symtab[i].addr && addr < symtab[i].addr + symtab[i].size) {
      return &symtab[i];
    }
  }
  return NULL;
}

static void load_elf32(FILE *fp, const Elf32_Ehdr *eh) {
  Elf32_Shdr *sh = malloc(sizeof(Elf32_Shdr) * eh->e_shnum);
  assert(sh);
  fseek(fp, eh->e_shoff, SEEK_SET);
  size_t nread = fread(sh, sizeof(Elf32_Shdr), eh->e_shnum, fp);
  assert(nread == eh->e_shnum);

  // Locate .symtab and its companion string table (.strtab pointed by sh_link).
  Elf32_Shdr *sym_sh = NULL;
  for (int i = 0; i < eh->e_shnum; i++) {
    if (sh[i].sh_type == SHT_SYMTAB) { sym_sh = &sh[i]; break; }
  }
  if (sym_sh == NULL) {
    Log("ftrace: ELF has no .symtab, skipping");
    free(sh); return;
  }
  Elf32_Shdr *str_sh = &sh[sym_sh->sh_link];

  char *strtab = malloc(str_sh->sh_size);
  assert(strtab);
  fseek(fp, str_sh->sh_offset, SEEK_SET);
  nread = fread(strtab, 1, str_sh->sh_size, fp);
  assert(nread == str_sh->sh_size);

  int n_ent = sym_sh->sh_size / sym_sh->sh_entsize;
  Elf32_Sym *syms = malloc(sizeof(Elf32_Sym) * n_ent);
  assert(syms);
  fseek(fp, sym_sh->sh_offset, SEEK_SET);
  nread = fread(syms, sizeof(Elf32_Sym), n_ent, fp);
  assert(nread == n_ent);

  symtab = malloc(sizeof(FSym) * n_ent);
  assert(symtab);
  for (int i = 0; i < n_ent; i++) {
    if (ELF32_ST_TYPE(syms[i].st_info) != STT_FUNC) continue;
    if (syms[i].st_size == 0) continue;
    symtab[nr_sym].name = strdup(strtab + syms[i].st_name);
    symtab[nr_sym].addr = syms[i].st_value;
    symtab[nr_sym].size = syms[i].st_size;
    nr_sym++;
  }
  // Sorting is only cosmetic for the dump but it makes the log easier to read
  // when find_sym() ever misses a hit during debugging.
  qsort(symtab, nr_sym, sizeof(FSym), sym_cmp);

  Log("ftrace: loaded %d FUNC symbols", nr_sym);
  free(sh); free(strtab); free(syms);
}

void init_ftrace(const char *elf_file) {
  if (elf_file == NULL) {
    Log("ftrace: --elf not given, function call tracer disabled");
    return;
  }
  FILE *fp = fopen(elf_file, "rb");
  if (fp == NULL) {
    Log("ftrace: can not open ELF '%s', tracer disabled", elf_file);
    return;
  }

  unsigned char ident[EI_NIDENT];
  if (fread(ident, 1, EI_NIDENT, fp) != EI_NIDENT
      || memcmp(ident, ELFMAG, SELFMAG) != 0) {
    Log("ftrace: '%s' is not a valid ELF, tracer disabled", elf_file);
    fclose(fp); return;
  }
  if (ident[EI_CLASS] != ELFCLASS32) {
    Log("ftrace: only ELF32 is supported in this build, got class=%d",
        ident[EI_CLASS]);
    fclose(fp); return;
  }
  fseek(fp, 0, SEEK_SET);
  Elf32_Ehdr eh;
  if (fread(&eh, 1, sizeof(eh), fp) != sizeof(eh)) {
    Log("ftrace: short read on ELF header");
    fclose(fp); return;
  }
  load_elf32(fp, &eh);
  fclose(fp);
}

// Hook called from the interpreter right after a jal/jalr executes
// (so pc=caller and target=callee).
//
// RV calling-convention summary used here (PA2.4):
//   call : jal  rd=ra, OR jalr with rd=ra (and rs1!=ra)
//   ret  : jalr rd=x0, rs1=ra            (the canonical `ret`)
//   tail : jal/jalr with rd=x0 to elsewhere -> log as a "tail" for clarity
// Everything else (e.g. jalr to a known callee with rd=x0 but rs1!=ra) is
// reported as "jal" / "jalr" so we never silently drop a transfer.
void ftrace_jal(vaddr_t pc, int rd, vaddr_t target) {
  (void)pc; (void)rd; (void)target;
  if (!(CONFIG_FTRACE_COND)) return;
  const FSym *s = find_sym(target);
  const char *kind = (rd == 1) ? "call" : (rd == 0 ? "tail" : "jal ");
  if (rd == 1) call_depth++;
  log_write("ftrace: " FMT_WORD " %*s[%s] %s@" FMT_WORD "\n",
      pc, call_depth * 2, "", kind,
      s ? s->name : "?", target);
}

void ftrace_jalr(vaddr_t pc, int rd, int rs1, vaddr_t target) {
  (void)pc; (void)rd; (void)rs1; (void)target;
  if (!(CONFIG_FTRACE_COND)) return;
  const char *kind;
  if (rd == 0 && rs1 == 1) {  // jalr x0, ra, 0 = ret
    kind = "ret ";
    if (call_depth > 0) call_depth--;
  } else if (rd == 1) {
    kind = "call";
    call_depth++;
  } else if (rd == 0) {
    kind = "tail";
  } else {
    kind = "jalr";
  }
  const FSym *s = find_sym(target);
  log_write("ftrace: " FMT_WORD " %*s[%s] %s@" FMT_WORD "\n",
      pc, call_depth * 2, "", kind,
      s ? s->name : "?", target);
}

#endif
