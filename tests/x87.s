.text
x87:
  fldt (%rax)
  fstpt -16(%rbp)
  flds (%rsp)
  fldl (%rsp)
  fstps (%rsp)
  fstpl (%rsp)
  fildll (%rsp)
  faddl (%rsp)
  fchs
  faddp
  fmulp
  fsubp
  fsubrp
  fdivp
  fdivrp
  fucomip %st(1), %st
  fstp %st(0)
  ret
