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

#include "sdb.h"

#define NR_WP 32
#define WP_EXPR_LEN 128

typedef struct watchpoint {
  int NO;
  struct watchpoint *next;
  char expr_str[WP_EXPR_LEN];
  word_t last_val;
} WP;

static WP wp_pool[NR_WP] = {};
static WP *head = NULL, *free_ = NULL;

void init_wp_pool() {
  int i;
  for (i = 0; i < NR_WP; i ++) {
    wp_pool[i].NO = i;
    wp_pool[i].next = (i == NR_WP - 1 ? NULL : &wp_pool[i + 1]);
    wp_pool[i].expr_str[0] = '\0';
    wp_pool[i].last_val = 0;
  }

  head = NULL;
  free_ = wp_pool;
}

/* Pop a node off the free-list. */
static WP* new_wp(void) {
  if (free_ == NULL) {
    printf("watchpoint pool exhausted (max %d)\n", NR_WP);
    return NULL;
  }
  WP *wp = free_;
  free_ = free_->next;
  wp->next = NULL;
  return wp;
}

/* Push back to the free-list (caller already detached from `head`). */
static void free_wp(WP *wp) {
  wp->expr_str[0] = '\0';
  wp->last_val = 0;
  wp->next = free_;
  free_ = wp;
}

bool wp_add(const char *expr_text) {
  if (expr_text == NULL || expr_text[0] == '\0') {
    printf("watchpoint: empty expression\n");
    return false;
  }
  /* Evaluate once now so we have an initial value to diff against. We make a
   * mutable copy because expr() may modify the tokens table — keep the
   * original string intact for re-evaluation. */
  char eval_buf[WP_EXPR_LEN];
  if (strlen(expr_text) >= WP_EXPR_LEN) {
    printf("watchpoint: expression too long (>%d chars)\n", WP_EXPR_LEN - 1);
    return false;
  }
  strncpy(eval_buf, expr_text, WP_EXPR_LEN);
  eval_buf[WP_EXPR_LEN - 1] = '\0';

  bool ok = false;
  word_t v = expr(eval_buf, &ok);
  if (!ok) {
    printf("watchpoint: initial expression evaluation failed: %s\n", expr_text);
    return false;
  }

  WP *wp = new_wp();
  if (wp == NULL) return false;
  strncpy(wp->expr_str, expr_text, WP_EXPR_LEN);
  wp->expr_str[WP_EXPR_LEN - 1] = '\0';
  wp->last_val = v;

  /* Append to the tail of the used-list so `info w` shows insertion order. */
  if (head == NULL) {
    head = wp;
  } else {
    WP *tail = head;
    while (tail->next != NULL) tail = tail->next;
    tail->next = wp;
  }
  printf("Watchpoint %d: %s\n", wp->NO, wp->expr_str);
  return true;
}

bool wp_delete_by_no(int no) {
  WP **link = &head;
  while (*link != NULL) {
    if ((*link)->NO == no) {
      WP *target = *link;
      *link = target->next;
      target->next = NULL;
      free_wp(target);
      printf("Watchpoint %d deleted\n", no);
      return true;
    }
    link = &(*link)->next;
  }
  printf("No watchpoint number %d\n", no);
  return false;
}

void wp_list_print(void) {
  if (head == NULL) {
    printf("No watchpoints.\n");
    return;
  }
  printf("Num  What\n");
  for (WP *wp = head; wp != NULL; wp = wp->next) {
    printf("%-4d %s\n", wp->NO, wp->expr_str);
  }
}

bool wp_check_changes(void) {
  bool any_changed = false;
  for (WP *wp = head; wp != NULL; wp = wp->next) {
    char buf[WP_EXPR_LEN];
    strncpy(buf, wp->expr_str, WP_EXPR_LEN);
    buf[WP_EXPR_LEN - 1] = '\0';
    bool ok = false;
    word_t v = expr(buf, &ok);
    if (!ok) {
      /* Don't spam each cycle if the expression has become invalid — once is
       * enough to alert the user. Set last_val to v (0) so we don't repeat. */
      printf("Watchpoint %d: expression became invalid: %s\n", wp->NO, wp->expr_str);
      wp->last_val = 0;
      continue;
    }
    if (v != wp->last_val) {
      printf("Watchpoint %d: %s\n  old value = " FMT_WORD "\n  new value = " FMT_WORD "\n",
             wp->NO, wp->expr_str, wp->last_val, v);
      wp->last_val = v;
      any_changed = true;
    }
  }
  return any_changed;
}
