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

#ifndef __SDB_H__
#define __SDB_H__

#include <common.h>

word_t expr(char *e, bool *success);

/* --- watchpoint API exposed to sdb.c and cpu-exec.c ---------------------- */

bool wp_add(const char *expr_text);
bool wp_delete_by_no(int no);
void wp_list_print(void);

/* Re-evaluate every active watchpoint exactly once. Returns true if any of
 * them changed value (the sdb caller is expected to stop NEMU in that case).
 * Prints a one-line notice per triggered watchpoint. */
bool wp_check_changes(void);

#endif
