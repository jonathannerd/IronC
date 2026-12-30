.text
  leaq 8(%rsi,%rdi,8),%rdx
  leaq (%rax,%rcx),%rdx
  movq (%r12,%r12,4),%r13
  movq %r9,(%r13,%rax,2)
  movl -128(%rsp,%r12,1),%eax
  movl %r8d,127(%rbp,%r10,8)
  movq -129(%r13,%r8,8),%r10
  movq 128(%rbx,%rdi,4),%rdi
  movq (,%rcx,2),%rdx
  movq %rax,12345(,%r12,4)
  leaq -2147483648(,%r8,8),%r9
  addsd 4(%r8,%r9,4),%xmm0
  lock xaddq %rdx,(%r13,%r12)
  call *(%r9,%r11,8)
  ret
