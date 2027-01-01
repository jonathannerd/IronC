.text
.globl products
products:
  imulq $-2147483648, %r11
  imulq $-129, %rax
  imulq $-128, %rbx
  imulq $127, %r8
  imulq $128, %rax
  imulq $2147483647, %r15
  ret
