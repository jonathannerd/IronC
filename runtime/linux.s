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
.globl read
read:
  movl $0, %eax
  syscall
  ret
.globl open
open:
  movl $2, %eax
  syscall
  ret
.globl close
close:
  movl $3, %eax
  syscall
  ret
.globl lseek
lseek:
  movl $8, %eax
  syscall
  ret
.globl rename
rename:
  movl $82, %eax
  syscall
  ret
.globl __iron_mkdir
__iron_mkdir:
  movl $83, %eax
  syscall
  ret
.globl rmdir
rmdir:
  movl $84, %eax
  syscall
  ret
.globl unlink
unlink:
  movl $87, %eax
  syscall
  ret
.globl __iron_readlink
__iron_readlink:
  movl $89, %eax
  syscall
  ret
.globl __iron_random
__iron_random:
  movl $318, %eax
  syscall
  ret
.globl chmod
chmod:
  movl $90, %eax
  syscall
  ret
.section .note.GNU-stack,"",@progbits
