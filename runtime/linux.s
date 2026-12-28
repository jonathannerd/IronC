.text
.globl write
write:
  movl $1, %eax
  syscall
  ret
.globl _exit
_exit:
  movl $60, %eax
  syscall
  ud2
.globl __iron_map
__iron_map:
  movq %rdi, %rsi
  xorl %edi, %edi
  movl $3, %edx
  movl $34, %r10d
  movq $-1, %r8
  xorl %r9d, %r9d
  movl $9, %eax
  syscall
  ret
.globl __iron_unmap
__iron_unmap:
  movl $11, %eax
  syscall
  ret
.section .note.GNU-stack,"",@progbits
