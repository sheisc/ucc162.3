#ifndef __STDARG_H_
#define __STDARG_H_

/**
	x86-64 (System V AMD64 ABI) variable arguments.

	va_list is compatible with the one used by GCC/glibc, so that it
	can be passed to vprintf() and friends.
	The prologue of a variadic function saves the argument registers in
	the register save area and builds a va_list prototype, which is
	copied by __ucc_va_start() (handled by the UCC code generator).
	va_arg() supports integer, pointer and floating point types
	(structure arguments are not supported by va_arg()).
 */
typedef struct __ucc_va_list_tag
{
	unsigned int gp_offset;
	unsigned int fp_offset;
	char *overflow_arg_area;
	char *reg_save_area;
} __ucc_va_list_tag;

#if !defined(_VA_LIST) && !defined(__VA_LIST_DEFINED)

#define _VA_LIST
#define _VA_LIST_DEFINED
typedef __ucc_va_list_tag __va_list[1];

#endif

typedef __va_list va_list;

void __ucc_va_start(__ucc_va_list_tag *ap);

/**
	__ucc_va_is_float(t) is a UCC built-in: 1 for floating types, 0 otherwise.
	Floating arguments are fetched from the SSE part of the register save area
	(16 bytes each, fp_offset from 48 to 176), the others from the general purpose
	part (8 bytes each, gp_offset from 0 to 48). When the registers are used up,
	the arguments are on stack (8 bytes each).
 */
#define __ucc_va_slot(ap, t)	\
	(__ucc_va_is_float(t) ?	\
	 ((ap)[0].fp_offset < 176 ? ((ap)[0].fp_offset += 16, (ap)[0].reg_save_area + (ap)[0].fp_offset - 16) :	\
	  ((ap)[0].overflow_arg_area += 8, (ap)[0].overflow_arg_area - 8)) :	\
	 ((ap)[0].gp_offset < 48 ? ((ap)[0].gp_offset += 8, (ap)[0].reg_save_area + (ap)[0].gp_offset - 8) :	\
	  ((ap)[0].overflow_arg_area += 8, (ap)[0].overflow_arg_area - 8)))

#define va_start(list, start) __ucc_va_start(list)
#define va_arg(list, t) (*(t *)__ucc_va_slot(list, t))
#define va_end(list) ((void)0)
#define va_copy(dst, src) ((dst)[0] = (src)[0])

typedef __ucc_va_list_tag *__gnuc_va_list;

#endif
