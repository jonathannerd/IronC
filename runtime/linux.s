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
.section .note.GNU-stack,"",@progbits
