# RV32M instruction tests. a0 = test number on failure, a0 = 0 on full
# success. ebreak terminates; NEMU prints "HIT GOOD TRAP" iff a0 == 0.
.section .text
.globl _start
_start:
  lui sp, 0x80008                  # sp = 0x80008000

# ---------- MUL (low 32 bits, sign-agnostic) ----------
  li a0, 1
  li t0, 6
  li t1, 7
  mul t2, t0, t1
  li t3, 42
  bne t2, t3, fail

  li a0, 2
  li t0, -3
  li t1, 5
  mul t2, t0, t1                   # -15
  li t3, -15
  bne t2, t3, fail

  li a0, 3
  li t0, 0x10000
  li t1, 0x10000
  mul t2, t0, t1                   # 2^32 -> low half is 0
  bnez t2, fail

# ---------- MULH (signed * signed, high 32) ----------
  li a0, 4
  li t0, -1
  li t1, -1
  mulh t2, t0, t1                  # (-1)*(-1)=1 -> high=0
  bnez t2, fail

  li a0, 5
  li t0, 0x10000                   # +65536
  li t1, 0x10000                   # +65536
  mulh t2, t0, t1                  # 2^32 -> high=1
  li t3, 1
  bne t2, t3, fail

  li a0, 6
  li t0, -1                        # 0xFFFFFFFF (signed: -1)
  li t1, 2
  mulh t2, t0, t1                  # -2 in 64b -> high=0xFFFFFFFF
  li t3, -1
  bne t2, t3, fail

# ---------- MULHU (unsigned * unsigned, high 32) ----------
  li a0, 7
  li t0, -1                        # 0xFFFFFFFF unsigned
  li t1, -1                        # 0xFFFFFFFF unsigned
  mulhu t2, t0, t1                 # high half of (2^32-1)^2 = 0xFFFFFFFE
  li t3, 0xFFFFFFFE
  bne t2, t3, fail

  li a0, 8
  li t0, 0x80000000
  li t1, 2
  mulhu t2, t0, t1                 # 2^31 * 2 = 2^32 -> high=1
  li t3, 1
  bne t2, t3, fail

# ---------- MULHSU (signed src1 * unsigned src2, high 32) ----------
  li a0, 9
  li t0, -1                        # signed -1
  li t1, 1                         # unsigned 1
  mulhsu t2, t0, t1                # -1 in 64b -> high=0xFFFFFFFF
  li t3, -1
  bne t2, t3, fail

  li a0, 10
  li t0, -1                        # signed -1
  li t1, -1                        # unsigned 0xFFFFFFFF
  mulhsu t2, t0, t1                # -(2^32-1) in 64b -> high=0xFFFFFFFF
  li t3, -1
  bne t2, t3, fail

# ---------- DIV (signed division) ----------
  li a0, 11
  li t0, 20
  li t1, 4
  div t2, t0, t1
  li t3, 5
  bne t2, t3, fail

  li a0, 12
  li t0, -20
  li t1, 4
  div t2, t0, t1                   # -5
  li t3, -5
  bne t2, t3, fail

  li a0, 13
  li t0, 20
  li t1, -4
  div t2, t0, t1                   # -5
  li t3, -5
  bne t2, t3, fail

  li a0, 14                        # x/0 -> -1 (per RISC-V spec)
  li t0, 123
  li t1, 0
  div t2, t0, t1
  li t3, -1
  bne t2, t3, fail

  li a0, 15                        # INT_MIN / -1 -> INT_MIN (signed overflow)
  li t0, 0x80000000
  li t1, -1
  div t2, t0, t1
  li t3, 0x80000000
  bne t2, t3, fail

# ---------- DIVU (unsigned) ----------
  li a0, 16
  li t0, 20
  li t1, 3
  divu t2, t0, t1
  li t3, 6
  bne t2, t3, fail

  li a0, 17                        # 0xFFFFFFFF / 2 = 0x7FFFFFFF
  li t0, -1
  li t1, 2
  divu t2, t0, t1
  li t3, 0x7FFFFFFF
  bne t2, t3, fail

  li a0, 18                        # x/0 -> 2^32-1
  li t0, 7
  li t1, 0
  divu t2, t0, t1
  li t3, -1
  bne t2, t3, fail

# ---------- REM (signed remainder) ----------
  li a0, 19
  li t0, 23
  li t1, 5
  rem t2, t0, t1                   # 3
  li t3, 3
  bne t2, t3, fail

  li a0, 20
  li t0, -23
  li t1, 5
  rem t2, t0, t1                   # -3 (truncation toward zero)
  li t3, -3
  bne t2, t3, fail

  li a0, 21                        # x%0 -> x
  li t0, 17
  li t1, 0
  rem t2, t0, t1
  li t3, 17
  bne t2, t3, fail

  li a0, 22                        # INT_MIN % -1 -> 0
  li t0, 0x80000000
  li t1, -1
  rem t2, t0, t1
  bnez t2, fail

# ---------- REMU (unsigned remainder) ----------
  li a0, 23
  li t0, 23
  li t1, 5
  remu t2, t0, t1                  # 3
  li t3, 3
  bne t2, t3, fail

  li a0, 24                        # 0xFFFFFFFF % 0x10 = 0xF
  li t0, -1
  li t1, 0x10
  remu t2, t0, t1
  li t3, 0xF
  bne t2, t3, fail

  li a0, 25                        # x%0 -> x (unsigned)
  li t0, 0xDEADBEEF
  li t1, 0
  remu t2, t0, t1
  li t3, 0xDEADBEEF
  bne t2, t3, fail

# ---------- final pass ----------
  li a0, 0
  ebreak

fail:
  # a0 already holds the test number
  ebreak
