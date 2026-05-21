# Zicsr + ecall + mret tests. a0 holds the failing test number; success
# leaves a0 = 0. ebreak terminates execution; NEMU prints "HIT GOOD TRAP"
# iff a0 == 0 at termination. Only the four PA2-mandated CSRs are touched:
#   mstatus (0x300), mtvec (0x305), mepc (0x341), mcause (0x342).
.section .text
.globl _start
_start:
  lui sp, 0x80008                  # sp = 0x80008000

# ---------- Test 1: csrrw write + csrrs read round trip ----------
  li a0, 1
  li t0, 0xdeadbeef
  csrrw zero, mepc, t0             # mepc = 0xdeadbeef
  csrrs t1, mepc, zero             # t1 = mepc
  bne t0, t1, fail

# ---------- Test 2: csrrwi (5-bit zero-extended immediate) ----------
  li a0, 2
  csrrwi zero, mcause, 7           # mcause = 7
  csrrs t0, mcause, zero
  li t1, 7
  bne t0, t1, fail

# ---------- Test 3: csrrwi full 5-bit immediate ----------
  li a0, 3
  csrrwi zero, mcause, 31          # mcause = 31 (max 5-bit unsigned)
  csrrs t0, mcause, zero
  li t1, 31
  bne t0, t1, fail

# ---------- Test 4: csrrs is read-then-set (OR) ----------
  li a0, 4
  li t0, 0xff00
  csrrw zero, mcause, t0           # mcause = 0xff00
  li t1, 0x00ff
  csrrs zero, mcause, t1           # mcause |= 0x00ff -> 0xffff
  csrrs t2, mcause, zero
  li t3, 0xffff
  bne t2, t3, fail

# ---------- Test 5: csrrc is read-then-clear (AND-NOT) ----------
  li a0, 5
  li t0, 0xffff
  csrrw zero, mcause, t0           # mcause = 0xffff
  li t1, 0x00ff
  csrrc zero, mcause, t1           # mcause &= ~0x00ff -> 0xff00
  csrrs t2, mcause, zero
  li t3, 0xff00
  bne t2, t3, fail

# ---------- Test 6: csrrs rd, csr, x0 must not write (read-only form) ----
  li a0, 6
  li t0, 0x55aa
  csrrw zero, mcause, t0           # mcause = 0x55aa
  csrrs t1, mcause, zero           # pure read; should NOT alter mcause
  li t2, 0x55aa
  bne t1, t2, fail
  csrrs t1, mcause, zero           # read again
  bne t1, t2, fail

# ---------- Test 7: csrrsi/csrrci immediate set/clear ----------
  li a0, 7
  csrrwi zero, mcause, 0           # mcause = 0
  csrrsi zero, mcause, 5           # mcause |= 5 -> 5
  csrrs t0, mcause, zero
  li t1, 5
  bne t0, t1, fail
  csrrci zero, mcause, 1           # mcause &= ~1 -> 4
  csrrs t0, mcause, zero
  li t1, 4
  bne t0, t1, fail

# ---------- Test 8: csrr alias (= csrrs rd, csr, x0) returns CSR value ----
  li a0, 8
  li t0, 0x12345678
  csrrw zero, mcause, t0
  csrr t1, mcause                  # pseudo-instruction
  li t2, 0x12345678
  bne t1, t2, fail

# ---------- Test 9: ecall raises trap, mret returns ----------
  li a0, 9
  la t0, trap_handler
  csrrw zero, mtvec, t0            # mtvec = trap_handler
  li t6, 0                         # t6 will be set to 0xc0de inside handler
  li a7, 0x42                      # cause / syscall number
ecall_site:
  ecall                            # traps to trap_handler; mret comes back here
  # handler set t6 = 0xc0de
  li t0, 0xc0de
  bne t6, t0, fail

# ---------- Test 10: mcause holds a7 at trap entry ----------
  li a0, 10
  csrrs t0, mcause, zero           # handler set mcause via isa_raise_intr
  li t1, 0x42
  bne t0, t1, fail

# ---------- Test 11: mepc captured the address of the ecall instruction ----
# Handler saved the original mepc into t5 before incrementing it.
  li a0, 11
  la t0, ecall_site
  bne t5, t0, fail

# ---------- All checks passed ----------
  li a0, 0
  ebreak

# Trap handler. Conventions: clobber t5, t6, and a4 only (not used by the
# checks that run after we return). Increment mepc past the trapping ecall
# so mret resumes at the instruction following ecall.
trap_handler:
  li t6, 0xc0de                    # marker so caller can verify we ran
  csrrs t5, mepc, zero             # t5 = original mepc (= addr of ecall)
  addi a4, t5, 4
  csrrw zero, mepc, a4             # mepc += 4
  mret

fail:
  ebreak
