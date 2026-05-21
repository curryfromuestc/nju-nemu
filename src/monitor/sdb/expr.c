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
#include <memory/vaddr.h>

/* We use the POSIX regex functions to process regular expressions.
 * Type 'man regex' for more information about POSIX regex functions.
 */
#include <regex.h>

enum {
  TK_NOTYPE = 256,
  TK_EQ,        // ==
  TK_NEQ,       // !=
  TK_AND,       // &&
  TK_NUM,       // decimal integer literal
  TK_HEX,       // 0x-prefixed hex integer literal
  TK_REG,       // $reg
  TK_DEREF,     // unary *
  TK_NEG,       // unary -
};

static struct rule {
  const char *regex;
  int token_type;
} rules[] = {
  /* Pay attention to the precedence level of different rules.
   * Longer / more-specific tokens must come before their shorter prefixes
   * (e.g. "==" before "=", "0x..." hex before decimal). */
  {" +",                       TK_NOTYPE},
  {"==",                       TK_EQ},
  {"!=",                       TK_NEQ},
  {"&&",                       TK_AND},
  {"0[xX][0-9a-fA-F]+",        TK_HEX},
  {"[0-9]+",                   TK_NUM},
  {"\\$[a-zA-Z_][a-zA-Z0-9_]*",TK_REG},
  {"\\+",                      '+'},
  {"-",                        '-'},
  {"\\*",                      '*'},
  {"/",                        '/'},
  {"\\(",                      '('},
  {"\\)",                      ')'},
};

#define NR_REGEX ARRLEN(rules)

static regex_t re[NR_REGEX] = {};

/* Rules are used for many times.
 * Therefore we compile them only once before any usage.
 */
void init_regex() {
  int i;
  char error_msg[128];
  int ret;

  for (i = 0; i < NR_REGEX; i ++) {
    ret = regcomp(&re[i], rules[i].regex, REG_EXTENDED);
    if (ret != 0) {
      regerror(ret, &re[i], error_msg, 128);
      panic("regex compilation failed: %s\n%s", error_msg, rules[i].regex);
    }
  }
}

typedef struct token {
  int type;
  char str[32];
} Token;

/* Generous upper bound — long random expressions from gen-expr easily exceed
 * the original 32. Bumped to 1024 so the test harness can stress us. */
#define MAX_TOKENS 1024
static Token tokens[MAX_TOKENS] __attribute__((used)) = {};
static int nr_token __attribute__((used))  = 0;

static bool make_token(char *e) {
  int position = 0;
  int i;
  regmatch_t pmatch;

  nr_token = 0;

  while (e[position] != '\0') {
    /* Try all rules one by one. */
    for (i = 0; i < NR_REGEX; i ++) {
      if (regexec(&re[i], e + position, 1, &pmatch, 0) == 0 && pmatch.rm_so == 0) {
        char *substr_start = e + position;
        int substr_len = pmatch.rm_eo;
        int type = rules[i].token_type;

        position += substr_len;

        if (type == TK_NOTYPE) break;

        if (nr_token >= MAX_TOKENS) {
          printf("too many tokens (>%d) in expression\n", MAX_TOKENS);
          return false;
        }
        tokens[nr_token].type = type;

        /* Only record the textual content for tokens whose value depends on
         * the lexeme (numbers, registers). Operators don't need it. */
        if (type == TK_NUM || type == TK_HEX || type == TK_REG) {
          if (substr_len >= (int)sizeof(tokens[nr_token].str)) {
            printf("token too long at position %d: %.*s\n",
                position - substr_len, substr_len, substr_start);
            return false;
          }
          memcpy(tokens[nr_token].str, substr_start, substr_len);
          tokens[nr_token].str[substr_len] = '\0';
        } else {
          tokens[nr_token].str[0] = '\0';
        }
        nr_token++;
        break;
      }
    }

    if (i == NR_REGEX) {
      printf("no match at position %d\n%s\n%*.s^\n", position, e, position, "");
      return false;
    }
  }

  return true;
}

/* --- recursive evaluator ------------------------------------------------- */

static bool check_parentheses(int p, int q, bool *bad) {
  *bad = false;
  /* Track every '(' and its matching ')'. The expression is fully wrapped iff
   * the leftmost '(' matches with the very last token AND the matching ')'
   * never appears in between. We also report any mismatch via *bad. */
  int depth = 0;
  bool wraps = (tokens[p].type == '(' && tokens[q].type == ')');
  for (int i = p; i <= q; i++) {
    if (tokens[i].type == '(') depth++;
    else if (tokens[i].type == ')') {
      depth--;
      if (depth < 0) { *bad = true; return false; }
      if (depth == 0 && i < q) wraps = false;
    }
  }
  if (depth != 0) { *bad = true; return false; }
  return wraps;
}

/* Precedence (higher number = higher precedence). Returns 0 for non-binary. */
static int precedence(int type) {
  switch (type) {
    case TK_AND:           return 1;
    case TK_EQ: case TK_NEQ: return 2;
    case '+': case '-':    return 3;
    case '*': case '/':    return 4;
    default:               return 0;
  }
}

/* Locate the "main operator" of tokens[p..q]: the binary operator at depth 0
 * with the lowest precedence; ties broken by choosing the rightmost (so that
 * left-associative ops fold correctly). Returns -1 if no binary op is found
 * at depth 0 (which usually means the leading token is a unary operator). */
static int find_main_op(int p, int q) {
  int depth = 0;
  int best = -1;
  int best_prec = 100;
  for (int i = p; i <= q; i++) {
    int t = tokens[i].type;
    if (t == '(') { depth++; continue; }
    if (t == ')') { depth--; continue; }
    if (depth != 0) continue;
    if (t == TK_DEREF || t == TK_NEG) continue;
    int prec = precedence(t);
    if (prec == 0) continue;
    if (prec <= best_prec) { best_prec = prec; best = i; }
  }
  return best;
}

static word_t eval(int p, int q, bool *ok) {
  if (!*ok) return 0;
  if (p > q) {
    printf("bad expression (empty subexpression)\n");
    *ok = false;
    return 0;
  }

  if (p == q) {
    Token *t = &tokens[p];
    switch (t->type) {
      case TK_NUM: {
        unsigned long v = strtoul(t->str, NULL, 10);
        return (word_t)v;
      }
      case TK_HEX: {
        unsigned long v = strtoul(t->str, NULL, 16);
        return (word_t)v;
      }
      case TK_REG: {
        bool s = false;
        word_t v = isa_reg_str2val(t->str + 1, &s);
        if (!s) {
          printf("unknown register: %s\n", t->str);
          *ok = false;
          return 0;
        }
        return v;
      }
      default:
        printf("bad single token (type=%d)\n", t->type);
        *ok = false;
        return 0;
    }
  }

  bool bad = false;
  if (check_parentheses(p, q, &bad)) {
    return eval(p + 1, q - 1, ok);
  }
  if (bad) {
    printf("bad expression (mismatched parentheses)\n");
    *ok = false;
    return 0;
  }

  int op = find_main_op(p, q);
  if (op < 0) {
    /* No binary op at depth 0 → must be a unary prefix. */
    int t = tokens[p].type;
    if (t == TK_DEREF) {
      word_t addr = eval(p + 1, q, ok);
      if (!*ok) return 0;
      return vaddr_read((vaddr_t)addr, 4);
    }
    if (t == TK_NEG) {
      word_t v = eval(p + 1, q, ok);
      if (!*ok) return 0;
      return (word_t)(-(sword_t)v);
    }
    printf("bad expression (no main operator found in tokens [%d..%d])\n", p, q);
    *ok = false;
    return 0;
  }

  word_t l = eval(p, op - 1, ok);
  if (!*ok) return 0;
  word_t r = eval(op + 1, q, ok);
  if (!*ok) return 0;

  switch (tokens[op].type) {
    case '+':    return l + r;
    case '-':    return l - r;
    case '*':    return l * r;
    case '/':
      if (r == 0) {
        printf("division by zero\n");
        *ok = false;
        return 0;
      }
      /* Unsigned division — matches the test oracle convention used by
       * the C-based gen-expr generator that targets `unsigned`. */
      return l / r;
    case TK_EQ:  return l == r;
    case TK_NEQ: return l != r;
    case TK_AND: return l && r;
    default:
      printf("bad operator type %d\n", tokens[op].type);
      *ok = false;
      return 0;
  }
}

/* A "value-producing" prior token means '*'/'-' here is binary; otherwise
 * they are unary deref / negation. Numbers, registers and ')' count as
 * value-producing. */
static bool prev_token_is_value(int i) {
  if (i == 0) return false;
  int t = tokens[i - 1].type;
  return t == TK_NUM || t == TK_HEX || t == TK_REG || t == ')';
}

word_t expr(char *e, bool *success) {
  if (!make_token(e)) {
    *success = false;
    return 0;
  }
  if (nr_token == 0) {
    *success = false;
    return 0;
  }

  for (int i = 0; i < nr_token; i++) {
    if (tokens[i].type == '*' && !prev_token_is_value(i)) tokens[i].type = TK_DEREF;
    if (tokens[i].type == '-' && !prev_token_is_value(i)) tokens[i].type = TK_NEG;
  }

  bool ok = true;
  word_t v = eval(0, nr_token - 1, &ok);
  *success = ok;
  return v;
}
