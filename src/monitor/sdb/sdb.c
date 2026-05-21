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
#include <cpu/cpu.h>
#include <memory/vaddr.h>
#include <readline/readline.h>
#include <readline/history.h>
#include "sdb.h"

static int is_batch_mode = false;

void init_regex();
void init_wp_pool();

/* We use the `readline' library to provide more flexibility to read from stdin. */
static char* rl_gets() {
  static char *line_read = NULL;

  if (line_read) {
    free(line_read);
    line_read = NULL;
  }

  line_read = readline("(nemu) ");

  if (line_read && *line_read) {
    add_history(line_read);
  }

  return line_read;
}

static int cmd_c(char *args) {
  cpu_exec(-1);
  return 0;
}


static int cmd_q(char *args) {
  /* Make sure cpu_exec() (if re-entered later) bails out instead of running
   * past NEMU_QUIT; the main loop also returns thanks to the -1 below. */
  extern NEMUState nemu_state;
  nemu_state.state = NEMU_QUIT;
  return -1;
}

static int cmd_help(char *args);

static int cmd_si(char *args) {
  /* "si" with no arg ⇒ one step; "si N" runs N. We accept a leading sign just
   * to give a clean error message instead of running 4 billion instructions. */
  uint64_t n = 1;
  if (args != NULL) {
    char *tok = strtok(args, " ");
    if (tok != NULL) {
      char *endp = NULL;
      long long val = strtoll(tok, &endp, 0);
      if (endp == tok || *endp != '\0' || val <= 0) {
        printf("si: argument must be a positive integer (got '%s')\n", tok);
        return 0;
      }
      n = (uint64_t)val;
    }
  }
  cpu_exec(n);
  return 0;
}

static int cmd_info(char *args) {
  if (args == NULL) {
    printf("info: subcommand required (r | w)\n");
    return 0;
  }
  char *sub = strtok(args, " ");
  if (sub == NULL) {
    printf("info: subcommand required (r | w)\n");
    return 0;
  }
  if (strcmp(sub, "r") == 0) {
    isa_reg_display();
  } else if (strcmp(sub, "w") == 0) {
    wp_list_print();
  } else {
    printf("info: unknown subcommand '%s'\n", sub);
  }
  return 0;
}

static int cmd_x(char *args) {
  if (args == NULL) {
    printf("x: usage: x N EXPR\n");
    return 0;
  }
  char *n_tok = strtok(args, " ");
  char *expr_tok = (n_tok != NULL) ? strtok(NULL, "") : NULL;
  if (n_tok == NULL || expr_tok == NULL) {
    printf("x: usage: x N EXPR\n");
    return 0;
  }
  char *endp = NULL;
  long n = strtol(n_tok, &endp, 0);
  if (endp == n_tok || *endp != '\0' || n <= 0) {
    printf("x: N must be a positive integer (got '%s')\n", n_tok);
    return 0;
  }

  bool ok = false;
  word_t start = expr(expr_tok, &ok);
  if (!ok) {
    printf("x: expression evaluation failed: %s\n", expr_tok);
    return 0;
  }

  for (long i = 0; i < n; i++) {
    vaddr_t addr = (vaddr_t)(start + (word_t)(i * 4));
    if ((i & 3) == 0) {
      if (i != 0) printf("\n");
      printf(FMT_WORD ":", addr);
    }
    word_t v = vaddr_read(addr, 4);
    printf(" 0x%08x", (uint32_t)v);
  }
  printf("\n");
  return 0;
}

static int cmd_p(char *args) {
  if (args == NULL) {
    printf("p: usage: p EXPR\n");
    return 0;
  }
  bool ok = false;
  word_t v = expr(args, &ok);
  if (!ok) {
    printf("p: expression evaluation failed: %s\n", args);
    return 0;
  }
  /* Print both decimal and hex for convenience, like GDB's `p/x`+`p/u`. */
  printf("$res = %u (" FMT_WORD ")\n", (unsigned)v, v);
  return 0;
}

static int cmd_w(char *args) {
  if (args == NULL || args[0] == '\0') {
    printf("w: usage: w EXPR\n");
    return 0;
  }
  wp_add(args);
  return 0;
}

static int cmd_d(char *args) {
  if (args == NULL) {
    printf("d: usage: d N\n");
    return 0;
  }
  char *tok = strtok(args, " ");
  if (tok == NULL) {
    printf("d: usage: d N\n");
    return 0;
  }
  char *endp = NULL;
  long no = strtol(tok, &endp, 0);
  if (endp == tok || *endp != '\0' || no < 0) {
    printf("d: N must be a non-negative integer (got '%s')\n", tok);
    return 0;
  }
  wp_delete_by_no((int)no);
  return 0;
}

static struct {
  const char *name;
  const char *description;
  int (*handler) (char *);
} cmd_table [] = {
  { "help", "Display information about all supported commands", cmd_help },
  { "c",    "Continue the execution of the program", cmd_c },
  { "q",    "Exit NEMU", cmd_q },
  { "si",   "si [N]: single-step N instructions (default 1)", cmd_si },
  { "info", "info r | info w: print registers or watchpoints", cmd_info },
  { "x",    "x N EXPR: scan N four-byte words starting from address EXPR", cmd_x },
  { "p",    "p EXPR: evaluate expression EXPR and print the result", cmd_p },
  { "w",    "w EXPR: pause when value of expression EXPR changes", cmd_w },
  { "d",    "d N: delete watchpoint number N", cmd_d },
};

#define NR_CMD ARRLEN(cmd_table)

static int cmd_help(char *args) {
  /* extract the first argument */
  char *arg = strtok(NULL, " ");
  int i;

  if (arg == NULL) {
    /* no argument given */
    for (i = 0; i < NR_CMD; i ++) {
      printf("%s - %s\n", cmd_table[i].name, cmd_table[i].description);
    }
  }
  else {
    for (i = 0; i < NR_CMD; i ++) {
      if (strcmp(arg, cmd_table[i].name) == 0) {
        printf("%s - %s\n", cmd_table[i].name, cmd_table[i].description);
        return 0;
      }
    }
    printf("Unknown command '%s'\n", arg);
  }
  return 0;
}

void sdb_set_batch_mode() {
  is_batch_mode = true;
}

void sdb_mainloop() {
  if (is_batch_mode) {
    cmd_c(NULL);
    return;
  }

  for (char *str; (str = rl_gets()) != NULL; ) {
    char *str_end = str + strlen(str);

    /* extract the first token as the command */
    char *cmd = strtok(str, " ");
    if (cmd == NULL) { continue; }

    /* treat the remaining string as the arguments,
     * which may need further parsing
     */
    char *args = cmd + strlen(cmd) + 1;
    if (args >= str_end) {
      args = NULL;
    }

#ifdef CONFIG_DEVICE
    extern void sdl_clear_event_queue();
    sdl_clear_event_queue();
#endif

    int i;
    for (i = 0; i < NR_CMD; i ++) {
      if (strcmp(cmd, cmd_table[i].name) == 0) {
        if (cmd_table[i].handler(args) < 0) { return; }
        break;
      }
    }

    if (i == NR_CMD) { printf("Unknown command '%s'\n", cmd); }
  }
}

void init_sdb() {
  /* Compile the regular expressions. */
  init_regex();

  /* Initialize the watchpoint pool. */
  init_wp_pool();
}
