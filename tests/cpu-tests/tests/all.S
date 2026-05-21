# Comprehensive RV32I instruction tests. On any failure, a0 holds the test
# number; on full success, a0=0. ebreak ends; NEMU prints "HIT GOOD TRAP" iff
# a0==0.
.section .text
.globl _start
_start:
  lui sp, 0x80008                  # sp = 0x80008000

# ---------- LUI / AUIPC ----------
  li a0, 1
  lui t0, 0x12345
  li t1, 0x12345000
  bne t0, t1, fail

  li a0, 2
  auipc t0, 0                       # t0 = pc of this auipc
  # We can't predict exact PC, but bits 11..0 must be 0.
  andi t2, t0, 0xfff
  bnez t2, fail

# ---------- ADDI / ADD / SUB ----------
  li a0, 3
  li t0, 5
  addi t1, t0, 7
  li t2, 12
  bne t1, t2, fail

  li a0, 4
  li t0, 100
  li t1, 200
  add t2, t0, t1
  li t3, 300
  bne t2, t3, fail

  li a0, 5
  li t0, 50
  li t1, 30
  sub t2, t0, t1
  li t3, 20
  bne t2, t3, fail

  li a0, 6
  li t0, 0xFFFFFFFF
  addi t1, t0, 1                    # wraps to 0
  bnez t1, fail

# ---------- AND / OR / XOR + immediates ----------
  li a0, 7
  li t0, 0xFF
  andi t1, t0, 0x0F
  li t2, 0x0F
  bne t1, t2, fail

  li a0, 8
  li t0, 0xF0
  ori t1, t0, 0x0F
  li t2, 0xFF
  bne t1, t2, fail

  li a0, 9
  li t0, 0xAA
  xori t1, t0, -1                   # bitwise NOT (sign-ext 0xFFF -> all-ones)
  li t2, 0xFFFFFF55
  bne t1, t2, fail

  li a0, 10
  li t0, 0xF0F0F0F0
  li t1, 0x0F0F0F0F
  and t2, t0, t1
  bnez t2, fail

  li a0, 11
  li t0, 0xF0F0F0F0
  li t1, 0x0F0F0F0F
  or t2, t0, t1
  li t3, 0xFFFFFFFF
  bne t2, t3, fail

  li a0, 12
  li t0, 0xAAAAAAAA
  li t1, 0xFFFFFFFF
  xor t2, t0, t1
  li t3, 0x55555555
  bne t2, t3, fail

# ---------- shifts (SLL/SRL/SRA + immediate) ----------
  li a0, 13
  li t0, 1
  slli t1, t0, 4
  li t2, 16
  bne t1, t2, fail

  li a0, 14
  li t0, 0x80000000
  srli t1, t0, 4
  li t2, 0x08000000
  bne t1, t2, fail

  li a0, 15
  li t0, 0x80000000
  srai t1, t0, 4
  li t2, 0xF8000000
  bne t1, t2, fail

  li a0, 16
  li t0, 0x1
  li t1, 31
  sll t2, t0, t1
  li t3, 0x80000000
  bne t2, t3, fail

  li a0, 17
  li t0, 0xFFFFFFFF
  li t1, 4
  srl t2, t0, t1
  li t3, 0x0FFFFFFF
  bne t2, t3, fail

  li a0, 18
  li t0, 0x80000000
  li t1, 31
  sra t2, t0, t1
  li t3, 0xFFFFFFFF
  bne t2, t3, fail

# ---------- comparisons (SLT/SLTU + immediate) ----------
  li a0, 19
  li t0, -1
  li t1, 0
  slt t2, t0, t1                    # -1 < 0 (signed)
  li t3, 1
  bne t2, t3, fail

  li a0, 20
  li t0, -1
  li t1, 0
  sltu t2, t0, t1                   # 0xFFFFFFFF u> 0
  bnez t2, fail

  li a0, 21
  li t0, 5
  slti t1, t0, 10
  li t2, 1
  bne t1, t2, fail

  li a0, 22
  li t0, -1
  sltiu t1, t0, 1                   # 0xFFFFFFFF u< 1 -> false
  bnez t1, fail

# ---------- branches ----------
  li a0, 23
  li t0, 5
  li t1, 5
  beq t0, t1, b_ok1
  j fail
b_ok1:
  li a0, 24
  li t0, 5
  li t1, 6
  bne t0, t1, b_ok2
  j fail
b_ok2:
  li a0, 25
  li t0, -1
  li t1, 1
  blt t0, t1, b_ok3
  j fail
b_ok3:
  li a0, 26
  li t0, 1
  li t1, -1
  bge t0, t1, b_ok4
  j fail
b_ok4:
  li a0, 27
  li t0, 1
  li t1, 0xFFFFFFFF
  bltu t0, t1, b_ok5
  j fail
b_ok5:
  li a0, 28
  li t0, 0xFFFFFFFF
  li t1, 1
  bgeu t0, t1, b_ok6
  j fail
b_ok6:
  li a0, 29
  li t0, 5
  li t1, 5
  bne t0, t1, fail                  # must NOT take

  li a0, 30
  li t0, 5
  li t1, 6
  beq t0, t1, fail                  # must NOT take

# ---------- loads / stores (word/half/byte + sign-extension) ----------
  li a0, 31
  la t0, scratch
  li t1, 0x12345678
  sw t1, 0(t0)
  lw t2, 0(t0)
  bne t1, t2, fail

  li a0, 32
  la t0, scratch
  li t1, 0xABCD
  sh t1, 4(t0)
  lhu t2, 4(t0)                     # unsigned -> 0x0000ABCD
  li t3, 0xABCD
  bne t2, t3, fail
  lh t2, 4(t0)                      # signed -> 0xFFFFABCD
  li t3, 0xFFFFABCD
  bne t2, t3, fail

  li a0, 33
  la t0, scratch
  li t1, 0x80
  sb t1, 8(t0)
  lbu t2, 8(t0)                     # 0x80 unsigned
  li t3, 0x80
  bne t2, t3, fail
  lb t2, 8(t0)                      # 0xFFFFFF80 signed
  li t3, 0xFFFFFF80
  bne t2, t3, fail

# ---------- JAL / JALR (call/return) ----------
  li a0, 34
  jal ra, leaf                      # leaf returns 42 in a1
  li t0, 42
  bne a1, t0, fail

  li a0, 35
  la t0, leaf2
  jalr ra, t0, 0
  li t0, 7
  bne a1, t0, fail

# ---------- final pass ----------
  li a0, 0
  ebreak

# ---- subroutines ----
leaf:
  li a1, 42
  jalr x0, ra, 0                    # ret
leaf2:
  li a1, 7
  jalr x0, ra, 0

fail:
  # a0 already holds the test number
  ebreak

.section .bss
.balign 16
scratch:
  .zero 64
