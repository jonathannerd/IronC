.text
.globl memcpy
memcpy:
  movq %rdi, %rax
  movq %rdx, %rcx
  rep movsb
  ret
.globl memset
memset:
  movq %rdi, %r8
  movl %esi, %eax
  movq %rdx, %rcx
  rep stosb
  movq %r8, %rax
  ret
.globl strlen
strlen:
  movq %rdi, %rax
Llen:
  movzbq (%rax), %rcx
  testq %rcx, %rcx
  je Lendlen
  addq $1, %rax
  jmp Llen
Lendlen:
  subq %rdi, %rax
  ret
.globl strcmp
strcmp:
  movq $-1, %rdx
.globl strncmp
strncmp:
Lstrings:
  testq %rdx, %rdx
  je Lequal
  movzbq (%rdi), %rax
  movzbq (%rsi), %rcx
  subl %ecx, %eax
  jne Lresult
  testq %rcx, %rcx
  je Lresult
  addq $1, %rdi
  addq $1, %rsi
  subq $1, %rdx
  jmp Lstrings
.globl memcmp
memcmp:
Lbytes:
  testq %rdx, %rdx
  je Lequal
  movzbq (%rdi), %rax
  movzbq (%rsi), %rcx
  subl %ecx, %eax
  jne Lresult
  addq $1, %rdi
  addq $1, %rsi
  subq $1, %rdx
  jmp Lbytes
Lequal:
  xorl %eax, %eax
Lresult:
  ret
.section .note.GNU-stack,"",@progbits
