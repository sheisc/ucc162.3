#ifndef TEMPLATE
#error "You must define TEMPLATE macro before include this file"
#endif



/*
  x86-64 (AT&T syntax) templates.

  Besides the operands %0, %1 and %2, the following escapes are expanded
  by PutASMCode() in x86linux.c according to the current operand width
  (4 bytes for int-sized operations, 8 bytes for long/pointer operations):
	%W		instruction suffix, 'l' or 'q'
	%Rxx	general purpose register xx, e.g. %Rax is %eax or %rax
	%D		sign extension of the accumulator, cltd or cqto
  Register operands are printed as 32-bit or 64-bit registers accordingly.

  Floating point arithmetic is still done by the x87 FPU. Scratch memory
  needed by conversions lives in the red zone below %rsp.
*/

TEMPLATE(X86_BORI4,     "or%W %2, %0")
TEMPLATE(X86_BORU4,     "or%W %2, %0")
TEMPLATE(X86_BORF4,     NULL)
TEMPLATE(X86_BORF8,     NULL)

TEMPLATE(X86_BXORI4,    "xor%W %2, %0")
TEMPLATE(X86_BXORU4,    "xor%W %2, %0")
TEMPLATE(X86_BXORF4,    NULL)
TEMPLATE(X86_BXORF8,    NULL)

TEMPLATE(X86_BANDI4,    "and%W %2, %0")
TEMPLATE(X86_BANDU4,    "and%W %2, %0")
TEMPLATE(X86_BANDF4,    NULL)
TEMPLATE(X86_BANDF8,    NULL)

TEMPLATE(X86_LSHI4,    "shl%W %2, %0")
TEMPLATE(X86_LSHU4,    "shl%W %2, %0")
TEMPLATE(X86_LSHF4,    NULL)
TEMPLATE(X86_LSHF8,    NULL)

TEMPLATE(X86_RSHI4,    "sar%W %2, %0")
TEMPLATE(X86_RSHU4,    "shr%W %2, %0")
TEMPLATE(X86_RSHF4,    NULL)
TEMPLATE(X86_RSHF8,    NULL)

TEMPLATE(X86_ADDI4,    "add%W %2, %0")
TEMPLATE(X86_ADDU4,    "add%W %2, %0")
TEMPLATE(X86_ADDF4,    "fadds %2")
TEMPLATE(X86_ADDF8,    "faddl %2")

TEMPLATE(X86_SUBI4,    "sub%W %2, %0")
TEMPLATE(X86_SUBU4,    "sub%W %2, %0")
TEMPLATE(X86_SUBF4,    "fsubs %2")
TEMPLATE(X86_SUBF8,    "fsubl %2")

TEMPLATE(X86_MULI4,    "imul%W %2, %0")
TEMPLATE(X86_MULU4,    "mul%W %2")
TEMPLATE(X86_MULF4,    "fmuls %2")
TEMPLATE(X86_MULF8,    "fmull %2")

TEMPLATE(X86_DIVI4,    "%D;idiv%W %2")
TEMPLATE(X86_DIVU4,    "mov%W $0, %Rdx;div%W %2")
TEMPLATE(X86_DIVF4,    "fdivs %2")
TEMPLATE(X86_DIVF8,    "fdivl %2")

TEMPLATE(X86_MODI4,    "%D;idiv%W %2")
TEMPLATE(X86_MODU4,    "mov%W $0, %Rdx;div%W %2")
TEMPLATE(X86_MODF4,    NULL)
TEMPLATE(X86_MODF8,    NULL)

TEMPLATE(X86_NEGI4,    "neg%W %0")
TEMPLATE(X86_NEGU4,    "neg%W %0")
TEMPLATE(X86_NEGF4,    "fchs")
TEMPLATE(X86_NEGF8,    "fchs")

TEMPLATE(X86_BCOMI4,   "not%W %0")
TEMPLATE(X86_BCOMU4,   "not%W %0")
TEMPLATE(X86_BCOMF4,   NULL)
TEMPLATE(X86_BCOMF8,   NULL)

TEMPLATE(X86_JZI4,     "cmp%W $0, %1;je %0")
TEMPLATE(X86_JZU4,     "cmp%W $0, %1;je %0")
TEMPLATE(X86_JZF4,     "fldz;fucompp;fnstsw %%ax;test $0x44, %%ah;jnp %0")
TEMPLATE(X86_JZF8,     "fldz;fucompp;fnstsw %%ax;test $0x44, %%ah;jnp %0")

TEMPLATE(X86_JNZI4,    "cmp%W $0, %1;jne %0")
TEMPLATE(X86_JNZU4,    "cmp%W $0, %1;jne %0")
TEMPLATE(X86_JNZF4,    "fldz;fucompp;fnstsw %%ax;test $0x44, %%ah;jp %0")
TEMPLATE(X86_JNZF8,    "fldz;fucompp;fnstsw %%ax;test $0x44, %%ah;jp %0")

TEMPLATE(X86_JEI4,     "cmp%W %2, %1;je %0")
TEMPLATE(X86_JEU4,     "cmp%W %2, %1;je %0")
TEMPLATE(X86_JEF4,     "flds %2;fucompp;fnstsw %%ax;test $0x44, %%ah;jnp %0")
TEMPLATE(X86_JEF8,     "fldl %2;fucompp;fnstsw %%ax;test $0x44, %%ah;jnp %0")

TEMPLATE(X86_JNEI4,    "cmp%W %2, %1;jne %0")
TEMPLATE(X86_JNEU4,    "cmp%W %2, %1;jne %0")
TEMPLATE(X86_JNEF4,    "flds %2;fucompp;fnstsw %%ax;test $0x44, %%ah;jp %0")
TEMPLATE(X86_JNEF8,    "fldl %2;fucompp;fnstsw %%ax;test $0x44, %%ah;jp %0")



TEMPLATE(X86_JGI4,     "cmp%W %2, %1;jg %0")
TEMPLATE(X86_JGU4,     "cmp%W %2, %1;ja %0")
TEMPLATE(X86_JGF4,     "flds %2;fucompp;fnstsw %%ax;test $0x1, %%ah;jne %0")
TEMPLATE(X86_JGF8,     "fldl %2;fucompp;fnstsw %%ax;test $0x1, %%ah;jne %0")

TEMPLATE(X86_JLI4,     "cmp%W %2, %1;jl %0")
TEMPLATE(X86_JLU4,     "cmp%W %2, %1;jb %0")
TEMPLATE(X86_JLF4,     "flds %2;fucompp;fnstsw %%ax;test $0x41, %%ah;jp %0")
TEMPLATE(X86_JLF8,     "fldl %2;fucompp;fnstsw %%ax;test $0x41, %%ah;jp %0")

TEMPLATE(X86_JGEI4,    "cmp%W %2, %1;jge %0")
TEMPLATE(X86_JGEU4,    "cmp%W %2, %1;jae %0")
TEMPLATE(X86_JGEF4,    "flds %2;fucompp;fnstsw %%ax;test $0x41, %%ah;jne %0")
TEMPLATE(X86_JGEF8,    "fldl %2;fucompp;fnstsw %%ax;test $0x41, %%ah;jne %0")

TEMPLATE(X86_JLEI4,    "cmp%W %2, %1;jle %0")
TEMPLATE(X86_JLEU4,    "cmp%W %2, %1;jbe %0")
TEMPLATE(X86_JLEF4,    "flds %2;fucompp;fnstsw %%ax;test $0x5, %%ah;jp %0")
TEMPLATE(X86_JLEF8,    "fldl %2;fucompp;fnstsw %%ax;test $0x5, %%ah;jp %0")



TEMPLATE(X86_EXTI1,    "movsbl %1, %0")
TEMPLATE(X86_EXTU1,    "movzbl %1, %0")
TEMPLATE(X86_EXTI2,    "movswl %1, %0")
TEMPLATE(X86_EXTU2,    "movzwl %1, %0")
TEMPLATE(X86_TRUI1,    "movb %%al, %0")
TEMPLATE(X86_TRUI2,    "movb %%al, %0")

/* 32-bit integer source */
TEMPLATE(X86_CVTI4F4,  "movl %1, %%r11d;movl %%r11d, -8(%%rsp);fildl -8(%%rsp);fstps %0")
TEMPLATE(X86_CVTI4F8,  "movl %1, %%r11d;movl %%r11d, -8(%%rsp);fildl -8(%%rsp);fstpl %0")
TEMPLATE(X86_CVTU4F4,  "movl %1, %%r11d;movq %%r11, -8(%%rsp);fildq -8(%%rsp);fstps %0")
TEMPLATE(X86_CVTU4F8,  "movl %1, %%r11d;movq %%r11, -8(%%rsp);fildq -8(%%rsp);fstpl %0")

TEMPLATE(X86_CVTF4,    "flds %1;fstpl %0") 

/* the result is left in %eax/%rax */
TEMPLATE(X86_CVTF4I4,  "flds %1;fnstcw -8(%%rsp);movzwl -8(%%rsp), %%eax;"
                       "orl $0x0c00, %%eax;movw %%ax, -6(%%rsp);fldcw -6(%%rsp);fistpll -16(%%rsp);"
                       "fldcw -8(%%rsp);mov%W -16(%%rsp), %Rax")
 
TEMPLATE(X86_CVTF4U4,  "flds %1;fnstcw -8(%%rsp);movzwl -8(%%rsp), %%eax;"
                       "orl $0x0c00, %%eax;movw %%ax, -6(%%rsp);fldcw -6(%%rsp);fistpll -16(%%rsp);"
                       "fldcw -8(%%rsp);mov%W -16(%%rsp), %Rax")
TEMPLATE(X86_CVTF8,    "fldl %1;fstps %0")

TEMPLATE(X86_CVTF8I4,  "fldl %1;fnstcw -8(%%rsp);movzwl -8(%%rsp), %%eax;"
                       "orl $0x0c00, %%eax;movw %%ax, -6(%%rsp);fldcw -6(%%rsp);fistpll -16(%%rsp);"
                       "fldcw -8(%%rsp);mov%W -16(%%rsp), %Rax")
 
TEMPLATE(X86_CVTF8U4,  "fldl %1;fnstcw -8(%%rsp);movzwl -8(%%rsp), %%eax;"
                       "orl $0x0c00, %%eax;movw %%ax, -6(%%rsp);fldcw -6(%%rsp);fistpll -16(%%rsp);"
                       "fldcw -8(%%rsp);mov%W -16(%%rsp), %Rax")
					
		
TEMPLATE(X86_INCI1,    "incb %0")
TEMPLATE(X86_INCU1,    "incb %0")
TEMPLATE(X86_INCI2,    "incw %0")
TEMPLATE(X86_INCU2,    "incw %0")				
TEMPLATE(X86_INCI4,    "inc%W %0")
TEMPLATE(X86_INCU4,    "inc%W %0")
TEMPLATE(X86_INCF4,    "fld1;fadds %0;fstps %0")

 
TEMPLATE(X86_INCF8,    "fld1;faddl %0;fstpl %0")

TEMPLATE(X86_DECI1,    "decb %0")
TEMPLATE(X86_DECU1,    "decb %0")
TEMPLATE(X86_DECI2,    "decw %0")
TEMPLATE(X86_DECU2,    "decw %0")
TEMPLATE(X86_DECI4,    "dec%W %0")
TEMPLATE(X86_DECU4,    "dec%W %0")

TEMPLATE(X86_DECF4,    "fld1;fsubs %0;fchs;fstps %0")
TEMPLATE(X86_DECF8,    "fld1;fsubl %0;fchs;fstpl %0")

TEMPLATE(X86_ADDR,     "leaq %1, %0")

TEMPLATE(X86_MOVI1,    "movb %1, %0")
TEMPLATE(X86_MOVI2,    "movw %1, %0")
TEMPLATE(X86_MOVI4,    "mov%W %1, %0")
TEMPLATE(X86_MOVB,     "leaq %1, %%r11;leaq %0, %%rdi;movq %%r11, %%rsi;movq %2, %%rcx;rep movsb")


TEMPLATE(X86_JMP,      "jmp %0")
TEMPLATE(X86_IJMP,     "jmp *%0(,%1,8)")

/*
  Stack frame (the %rbp chain is kept so that debuggers can walk the stack):
	...
	stack arguments		16(%rbp)
	return address		8(%rbp)
	old %rbp			0(%rbp)
	saved %rbx			-8(%rbp)
	locals, temporaries and register arguments
  %rsp is kept 16-byte aligned at every call site.
*/
TEMPLATE(X86_PROLOGUE, ".cfi_startproc;pushq %%rbp;.cfi_def_cfa_offset 16;.cfi_offset %%rbp, -16;"
                       "movq %%rsp, %%rbp;.cfi_def_cfa_register %%rbp;pushq %%rbx;.cfi_offset %%rbx, -24")
TEMPLATE(X86_PUSH,     "pushq %0")
TEMPLATE(X86_PUSHF4,   "subq $8, %%rsp;flds %0;fstps (%%rsp)")
TEMPLATE(X86_PUSHF8,   "subq $8, %%rsp;fldl %0;fstpl (%%rsp)")
TEMPLATE(X86_PUSHB,    "leaq %0, %%rsi;subq %2, %%rsp;movq %%rsp, %%rdi;movq %1, %%rcx;rep movsb")
TEMPLATE(X86_EXPANDF,  "subq %0, %%rsp")
TEMPLATE(X86_CALL,     "call %1")
TEMPLATE(X86_ICALL,    "call *%%r11")
TEMPLATE(X86_REDUCEF,  "addq %0, %%rsp")
TEMPLATE(X86_EPILOGUE, "movq -8(%%rbp), %%rbx;leave;.cfi_def_cfa %%rsp, 8;ret;.cfi_endproc")


TEMPLATE(X86_CLEAR,    "leaq %0, %%rdi;movq %1, %%rcx;xorl %%eax, %%eax;rep stosb")

TEMPLATE(X86_LDF4,     "flds %0")
TEMPLATE(X86_LDF8,     "fldl %0")
TEMPLATE(X86_STF4,     "fstps %0")
TEMPLATE(X86_STF8,     "fstpl %0")


TEMPLATE(X86_STF4_NO_POP,     "fsts %0")
TEMPLATE(X86_STF8_NO_POP,     "fstl %0")

TEMPLATE(X86_X87_POP,     "fstp %%st(0)")

/* the following templates are only used by the x86-64 back end */

/* 64-bit integer source */
TEMPLATE(X86_CVTI8F4,  "movq %1, %%r11;movq %%r11, -8(%%rsp);fildq -8(%%rsp);fstps %0")
TEMPLATE(X86_CVTI8F8,  "movq %1, %%r11;movq %%r11, -8(%%rsp);fildq -8(%%rsp);fstpl %0")
/* unsigned 64-bit: add 2^64 when the sign bit is set */
TEMPLATE(X86_CVTU8F4,  "movq %1, %%r11;movq %%r11, -8(%%rsp);fildq -8(%%rsp);testq %%r11, %%r11;jns 1f;"
                       "movl $0x5f800000, -12(%%rsp);fadds -12(%%rsp);1:;fstps %0")
TEMPLATE(X86_CVTU8F8,  "movq %1, %%r11;movq %%r11, -8(%%rsp);fildq -8(%%rsp);testq %%r11, %%r11;jns 1f;"
                       "movl $0x5f800000, -12(%%rsp);fadds -12(%%rsp);1:;fstpl %0")

/* load the function address for an indirect call */
TEMPLATE(X86_LDFADDR,  "movq %1, %%r11")
/* floating point return values / arguments are passed in SSE registers */
TEMPLATE(X86_RETF4,    "movss %0, %%xmm0")
TEMPLATE(X86_RETF8,    "movsd %0, %%xmm0")
TEMPLATE(X86_RECVF4,   "movss %%xmm0, %0")
TEMPLATE(X86_RECVF8,   "movsd %%xmm0, %0")

/**
  float/double ---> unsigned long, the result is left in %rax.
  Values >= 2^63 (0x5f000000 is 2^63 in float) do not fit in fistpll,
  so 2^63 is subtracted before the conversion and the sign bit is set afterwards.
*/
TEMPLATE(X86_CVTF4U8,  "flds %1;movl $0x5f000000, -20(%%rsp);flds -20(%%rsp);movq $0, %%r11;fcomip %%st(1), %%st;ja 1f;"
                       "fsubs -20(%%rsp);movabsq $0x8000000000000000, %%r11;1:;"
                       "fnstcw -8(%%rsp);movzwl -8(%%rsp), %%eax;orl $0x0c00, %%eax;movw %%ax, -6(%%rsp);fldcw -6(%%rsp);"
                       "fistpll -16(%%rsp);fldcw -8(%%rsp);movq -16(%%rsp), %%rax;xorq %%r11, %%rax")
TEMPLATE(X86_CVTF8U8,  "fldl %1;movl $0x5f000000, -20(%%rsp);flds -20(%%rsp);movq $0, %%r11;fcomip %%st(1), %%st;ja 1f;"
                       "fsubs -20(%%rsp);movabsq $0x8000000000000000, %%r11;1:;"
                       "fnstcw -8(%%rsp);movzwl -8(%%rsp), %%eax;orl $0x0c00, %%eax;movw %%ax, -6(%%rsp);fldcw -6(%%rsp);"
                       "fistpll -16(%%rsp);fldcw -8(%%rsp);movq -16(%%rsp), %%rax;xorq %%r11, %%rax")
