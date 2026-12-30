# Freestanding Linux x86-64 process entry. Find AT_PHDR and AT_PHNUM
# after the argv and envp terminators. Programs without TLS need no mapping.
.text
.globl _start
_start:
  xorl %ebp,%ebp
  leaq 8(%rsp),%rdi
  movl $2,%ecx
Largs:
  movq (%rdi),%rax
  addq $8,%rdi
  testq %rax,%rax
  jne Largs
  subl $1,%ecx
  jne Largs
  xorl %ebx,%ebx
  xorl %edx,%edx
Laux:
  movq (%rdi),%rax
  testq %rax,%rax
  je Lheaders
  cmpq $3,%rax
  jne Lnum
  movq 8(%rdi),%rbx
Lnum:
  cmpq $5,%rax
  jne Lnext
  movq 8(%rdi),%rdx
Lnext:
  addq $16,%rdi
  jmp Laux
Lheaders:
  testq %rbx,%rbx
  je Lmain
Lphdr:
  testq %rdx,%rdx
  je Lmain
  cmpl $7,(%rbx)
  je Ltls
  addq $56,%rbx
  subq $1,%rdx
  jmp Lphdr

# x86-64 variant II. The template is immediately below the thread pointer,
# rounded up to p_align. Anonymous pages supply zeroes for the .tbss tail.
Ltls:
  movq 48(%rbx),%rdx
  testq %rdx,%rdx
  je Lbad
  cmpq $4096,%rdx
  ja Lbad
  movq 40(%rbx),%r12
  addq %rdx,%r12
  subq $1,%r12
  xorl %eax,%eax
  subq %rdx,%rax
  andq %rax,%r12
  leaq 4103(%r12),%rsi
  andq $-4096,%rsi
  xorl %edi,%edi
  movl $3,%edx
  movl $34,%r10d
  movq $-1,%r8
  xorl %r9d,%r9d
  movl $9,%eax
  syscall
  testq %rax,%rax
  js Lbad
  movq %rax,%rdi
  addq %rax,%r12
  movq 16(%rbx),%rsi
  movq 32(%rbx),%rcx
  rep movsb
  movq %r12,(%r12)
  movq %r12,%rsi
  movl $4098,%edi
  movl $158,%eax
  syscall
  testq %rax,%rax
  jne Lbad
Lmain:
  movq (%rsp),%rdi
  leaq 8(%rsp),%rsi
  leaq 8(%rsi,%rdi,8),%rdx
  .weak __iron_environ
  leaq __iron_environ(%rip),%rax
  testq %rax,%rax
  je Lcallmain
  movq %rdx,(%rax)
Lcallmain:
  andq $-16,%rsp
  call main
  movl %eax,%r12d
# Weak references resolve to zero when the application needs no runtime.
# Handlers may write to a buffered stream, so run them before flushing.
  .weak __iron_run_handlers
  leaq __iron_run_handlers(%rip),%rax
  testq %rax,%rax
  je Lflush
  call *%rax
Lflush:
  .weak __iron_flush_streams
  leaq __iron_flush_streams(%rip),%rax
  testq %rax,%rax
  je Lexit
  call *%rax
Lexit:
  movl %r12d,%edi
  movl $60,%eax
  syscall
  ud2
Lbad:
  movl $127,%edi
  movl $60,%eax
  syscall
  ud2
.section .note.GNU-stack,"",@progbits
