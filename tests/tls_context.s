.text
.globl thread_pointer
thread_pointer:
  movq %fs:0,%rax
  ret
.globl select_context
select_context:
  movq %rdi,%rsi
  movl $4098,%edi
  movl $158,%eax
  syscall
  ret
.section .note.GNU-stack,"",@progbits
