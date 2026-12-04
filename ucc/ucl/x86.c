#include "ucl.h"
#include "ast.h"
#include "expr.h"
#include "gen.h"
#include "reg.h"
#include "target.h"
#include "output.h"

extern int SwitchTableNum;
enum ASMCode
{
#define TEMPLATE(code, str) code,
#include "x86linux.tpl"
#undef TEMPLATE
};

static const char * asmCodeName[] = {
#define TEMPLATE(code, str) #code,
#include "x86linux.tpl"
#undef TEMPLATE
};
const char * GetAsmCodeName(int code){
	return asmCodeName[code];
}

/**
	 TEMPLATE(X86_ORI4, 	"orl %2, %0")		X86_OR		I4
	 TEMPLATE(X86_ORU4, 	"orl %2, %0")					U4
	 TEMPLATE(X86_ORF4, 	NULL)						F4
	 TEMPLATE(X86_ORF8, 	NULL)						F8
	 
	 TEMPLATE(X86_XORI4,	"xorl %2, %0")			X86_XOR		I4
	 TEMPLATE(X86_XORU4,	"xorl %2, %0")					U4
	 TEMPLATE(X86_XORF4,	NULL)								F4
	 TEMPLATE(X86_XORF8,	NULL)								F8

 */
#define ASM_CODE(opcode, tcode) ((opcode << 2) + tcode - I4)
#define DST  inst->opds[0]
#define SRC1 inst->opds[1]
#define SRC2 inst->opds[2]
#define IsNormalRecord(rty) (rty->size != 1 && rty->size != 2 && rty->size != 4 && rty->size != 8)
/**
	 main:
		 pushl %ebp
		 pushl %ebx
		 pushl %esi
		 pushl %edi
		 movl %esp, %ebp
 */
/**
	x86-64:
	main:
		pushq %rbp
		movq %rsp, %rbp
		pushq %rbx
		subq $n, %rsp
 */
#define PRESERVE_REGS 1
#define SCRATCH_REGS  4
#define STACK_ALIGN_SIZE 8
/* System V AMD64 calling convention */
#define INT_ARG_REGS	6
#define FLT_ARG_REGS	8
/* register save area of variadic function: 6 general purpose and 8 SSE registers */
#define REG_SAVE_AREA_SIZE	(INT_ARG_REGS * 8 + FLT_ARG_REGS * 16)
/* size of va_list structure */
#define VA_LIST_SIZE	24
/* argument class */
enum { ARG_MEM, ARG_INT, ARG_FLT };

static char *IntArgRegs[] = { "%rdi", "%rsi", "%rdx", "%rcx", "%r8", "%r9" };
/* offset (relative to %rbp) of the va_list prototype in a variadic function */
static int VaListOffset;

static Symbol X87Top;
static int X87TCode;


/**
 * Put assembly code to move src into dst
 */
static void MoveInt(Symbol dst, Symbol src);

static void Move(int code, Symbol dst, Symbol src)
{
	Symbol opds[2];

	if (code == X86_MOVI4)
	{
		MoveInt(dst, src);
		return;
	}
	opds[0] = dst;
	opds[1] = src;
	PutASMCode(code, opds);
}

/**
	Size of the value in @p,
	0 when it is unknown (constants, registers, register indirect),
	in which case the width of current instruction is assumed.
 */
static int OpndSize(Symbol p)
{
	if (p->kind == SK_Constant || p->kind == SK_Register || p->kind == SK_IRegister || p->ty == NULL)
		return 0;
	return p->ty->size;
}

/**
	On x86-64, an int-sized value must be extended before it is used
	in a 64-bit operation.
 */
static int NeedExtend(Symbol p)
{
	int size;

	if (ASMWidth != 8)
		return 0;
	size = OpndSize(p);
	return size != 0 && size < 8;
}

static int IsSignedOpnd(Symbol p)
{
	return p->ty == NULL || ! IsUnsigned(p->ty) || p->ty->categ == POINTER;
}

static int RegNo(Symbol reg)
{
	return reg->val.i[0];
}

/**
	Extend the 32-bit value in register @reg to 64 bits in place
 */
static void ExtendInReg(Symbol reg, int sign)
{
	int no = RegNo(reg);

	if (sign)
		Print("\tmovslq %s, %s\n", RegName(no, 4), RegName(no, 8));
	else
		Print("\tmovl %s, %s\n", RegName(no, 4), RegName(no, 4));
}

/**
	Move integer @src to @dst, the width is ASMWidth.
	32-bit values are sign/zero-extended when ASMWidth is 8.
 */
static void MoveInt(Symbol dst, Symbol src)
{
	Symbol opds[2];

	if (NeedExtend(src))
	{
		int sign = IsSignedOpnd(src);
		char *s = ASMOperand(src, 4);

		if (dst->reg != NULL)
		{
			int no = RegNo(dst->reg);

			if (sign)
				Print("\tmovslq %s, %s\n", s, RegName(no, 8));
			else
				Print("\tmovl %s, %s\n", s, RegName(no, 4));
		}
		else
		{
			if (sign)
				Print("\tmovslq %s, %%r11\n", s);
			else
				Print("\tmovl %s, %%r11d\n", s);
			Print("\tmovq %%r11, %s\n", ASMOperand(dst, 8));
		}
		return;
	}
	opds[0] = dst;
	opds[1] = src;
	PutASMCode(X86_MOVI4, opds);
}

/**
	Make sure that the source operand @index of a 64-bit instruction
	holds a 64-bit value.
 */
static void PrepareSrc(IRInst inst, int index)
{
	Symbol p = inst->opds[index];
	Symbol reg;

	if (p == NULL || ! NeedExtend(p))
		return;
	if (p->reg != NULL)
	{
		ExtendInReg(p->reg, IsSignedOpnd(p));
		UsedRegs |= 1 << RegNo(p->reg);
		return;
	}
	reg = GetReg();
	MoveInt(reg, p);
	inst->opds[index] = reg;
}

static int GetListLen(Symbol reg){
	int len = 0;
	Symbol next = reg->link;
	while(next){
		len++;
		next = next->link;
	}
	return len;
}


/**
 * Mark the variable is in register
 */
/**
	This function only add @v into @reg link-list, 
	and we are sure that @v is a SK_Temp.
	This function is different from static Symbol PutInReg(Symbol p),
		whick @p could be SK_Variable.
 */
static void AddVarToReg(Symbol reg, Symbol v)
{

	assert(v->kind == SK_Temp );
	assert(GetListLen(reg) == 0);

	v->link = reg->link;
	reg->link = v;
	v->reg = reg;
}


/**
 * When a variable is modified, if it is not in a register, do nothing;
 * otherwise, spill othere variables in this register, set the variable's
 * needWB flag.(need write back to memory)
 */
static void ModifyVar(Symbol p)
{
	Symbol reg;

	if (p->reg == NULL)
		return;

	p->needwb = 0;
	reg = p->reg;
	/**
		The following assertion seems to be right.
		In fact, the only thing we have to do here 
		is set
		p->needwb = 1; 	?
	 */
	assert(GetListLen(reg) == 1);
	assert(p == reg->link);

	SpillReg(reg);
	
	AddVarToReg(reg, p);

	p->needwb = 1;
}

/**
 * Allocate register for instruction operand. index indicates which operand
 */
static void AllocateReg(IRInst inst, int index)
{
	Symbol reg;
	Symbol p;

	p = inst->opds[index];

	/* In x86, UCC only allocates register for temporary */
	if (p->kind != SK_Temp)
		return;

	/* if it is already in a register, mark the register as used by current uil */
	if (p->reg != NULL)
	{
		UsedRegs |= 1 << p->reg->val.i[0];
		return;
	}
	/*
	 in x86, the first source operand is also destination operand, 
	 reuse the first source operand's register if the first source operand 
	 will not be used after this instruction
	*/
	if (index == 0 && SRC1->ref == 1 && SRC1->reg != NULL)
	{
		reg = SRC1->reg;
		reg->link = NULL;
		AddVarToReg(reg, p);
		return;
	}

	/*
	 get a register, if the operand is not destination operand, load the 
	 variable into the register
	*/
	reg = GetReg();
	if (index != 0)
	{
		/* a 64-bit value is always loaded completely */
		int save = ASMWidth;

		if (OpndSize(p) == 8)
			ASMWidth = 8;
		Move(X86_MOVI4, reg, p);
		ASMWidth = save;
	}
	AddVarToReg(reg, p);
}

/**
 * Before executing an float instruction, UCC ensures that only TOP register of x87 stack 
 * may be used. And whenenver a basic block ends, save the x87 stack top if needed. Thus
 * we can assure that when entering and leaving each basic block, the x87 register stack
 * is in init status.
 */
static void SaveX87Top(void)
{
	if (X87Top == NULL)
		return;

	assert(X87Top->kind == SK_Temp);
	if (X87Top->needwb && X87Top->ref > 0)
	{
		/**
			 TEMPLATE(X86_LDF4, 	"flds %0")
			 TEMPLATE(X86_LDF8, 	"fldl %0")
			 TEMPLATE(X86_STF4, 	"fstps %0")
			 TEMPLATE(X86_STF8, 	"fstpl %0")
		*/
		PutASMCode(X86_STF4 + X87TCode - F4, &X87Top);
	}
	X87Top = NULL;
}

/**
 * Emit floating point branch instruction
 */
static void EmitX87Branch(IRInst inst, int tcode)
{
	/* see EmitBranch(). We have called ClearRegs() before jumping. */
	PutASMCode(X86_LDF4 + tcode - F4, &SRC1);
	PutASMCode(ASM_CODE(inst->opcode, tcode), inst->opds);

}

/**
	@index
		0		DST
		1		SRC1
		2		SRC2
 */
static int IsLiveAfterCurEmit(IRInst inst,int index){
	int isLive = 1;
	/* Try decrement ref */
	if (! (inst->opcode >= JZ && inst->opcode <= IJMP) &&
		    inst->opcode != CALL){
		DST->ref--;
		if (SRC1 && SRC1->kind != SK_Function) SRC1->ref--;
		if (SRC2 && SRC2->kind != SK_Function) SRC2->ref--;
	}
	isLive = (inst->opds[index]->ref > 0);

	/* roll back */
	if (! (inst->opcode >= JZ && inst->opcode <= IJMP) &&
		    inst->opcode != CALL){
		DST->ref++;
		if (SRC1 && SRC1->kind != SK_Function) SRC1->ref++;
		if (SRC2 && SRC2->kind != SK_Function) SRC2->ref++;
	}	
	return isLive;
}

/**
 * Emit floating point move instruction
 */
static void EmitX87Move(IRInst inst, int tcode)
{
	/* let X87 TOP be the first source operand */
	if (X87Top != SRC1)
	{
		SaveX87Top();
		/* TEMPLATE(X86_LDF4,	   "flds %0") */
		PutASMCode(X86_LDF4 + tcode - F4, &SRC1);
	}

	/* only put temporary in register */
	/**
		Because 
		TryAddValue(Type ty, int op, Symbol src1, Symbol src2) in gen.c
		knows nothing about X87 FPU,
		It seems that we have to 
	*/
	if (DST->kind != SK_Temp)
	{		
		/**
			When we get here, we are sure that
			SRC1 are on the TOP of X87 stack.
			We will do the following:
			(1) store X87 top to DST, by X86_STF4_NO_POP / X86_STF4
			(2) if SRC1 is a temporary and still alive later,
				mark SRC1 be the X87Top.
			     else
			     	mark X87Top = NULL;
		 */		
		if(SRC1->kind == SK_Temp  && IsLiveAfterCurEmit(inst,1)){
			PutASMCode(X86_STF4_NO_POP + tcode - F4, &DST);
			SRC1->needwb = 1;
			X87Top = SRC1;
			X87TCode = tcode;
		}else{
			PutASMCode(X86_STF4 + tcode - F4, &DST);
			X87Top = NULL;
		}

	}
	else
	{
		/**
			It seems that
			the  situations we Move value To a temporary variable 
			are
			(1)in function EmitDeref().
			(2)a = b > 1? c:d;
		 */		
		DST->needwb = 1;
		X87Top = DST;
		X87TCode = tcode;
	}

}

/**
 * Emit floating point assign instruction
 */
 /*	1.23f + 1.1f,	1.0 * 2.0	,  -a,  see opcode.h */
static void EmitX87Assign(IRInst inst, int tcode)
{
	/* SRC2 could be NULL when it is a unary operator, like '-a' */
	assert(DST->kind == SK_Temp && SRC1 != NULL);
	/* PRINT_CUR_IRInst(inst); */
	if(SRC1 != X87Top){
		SaveX87Top();
		PutASMCode(X86_LDF4 + tcode - F4, &SRC1);
	}else{
		/**
			void GetValue(void){
				float f1 = 1.0f, f2;
				f2 = f1+1.0f;
				f2 = (f1+1.0f)+(f1+1.0f);
				printf("%f \n",f2);
			}	
			If SRC1 is also SRC2, or SRC1 is still alive after current emit,
			we copy the top to memory of SRC1, because DST will be 
			the X87 top later.
			Else,
				we can discard SRC1 later, no need to write back.
		 */		 
		if(SRC1 == SRC2 || IsLiveAfterCurEmit(inst,1)){
			PutASMCode(X86_STF4_NO_POP + tcode - F4, &SRC1);
		}		
	}
	/**
		TEMPLATE(X86_ADDF8,    "faddl %2")
		TEMPLATE(X86_SUBF8,    "fsubl %2")
	 */	
	PutASMCode(ASM_CODE(inst->opcode, tcode), inst->opds);
	/* now DST be the new TOP of X87 */
	DST->needwb = 1;
	X87Top = DST;
	X87TCode = tcode;

}

/**
 * Emit assembly code for block move
 */
static void EmitMoveBlock(IRInst inst)
{

	if(inst->ty->size == 0){
		return;
	}

	SpillReg(X86Regs[EDI]);
	SpillReg(X86Regs[ESI]);
	SpillReg(X86Regs[ECX]);
	/**
		 typedef struct{
			 int data[10];
		 }Data;
		 Data a,b;
		 int main(){
			 a = b;
			 return 0;
		 }
		--------------------
		
		 leal a, %edi
		 leal b, %esi
		 movl $40, %ecx
		 rep movsb

	 */
	SRC2 = IntConstant(inst->ty->size);
	/* TEMPLATE(X86_MOVB,	   "leal %0, %%edi;leal %1, %%esi;movl %2, %%ecx;rep movsb") */
	PutASMCode(X86_MOVB, inst->opds);
}

/**
 * Emit assembly code for move
 */
static void EmitMove(IRInst inst)
{
	int tcode = TypeCode(inst->ty);
	Symbol reg;
	/* PRINT_DEBUG_INFO(("%s",GetAsmCodeName(X86_X87_POP))); */
	if (tcode == F4 || tcode == F8)
	{
		EmitX87Move(inst, tcode);
		return;
	}

	if (tcode == B)
	{
		EmitMoveBlock(inst);
		return;
	}

	switch (tcode)
	{
	case I1: case U1:
		/**
			char a,b;
			int main(){
				a = b;
				a = '3';
				return 0;
			}

			----------------------------------------
			movb b, %al
			movb %al, a
			
			movb $51, a		...>> SK_Constant

		 */
		if (SRC1->kind == SK_Constant)
		{
			/* TEMPLATE(X86_MOVI1,    "movb %1, %0") */
			Move(X86_MOVI1, DST, SRC1);
		}
		else
		{
			reg = GetByteReg();
			Move(X86_MOVI1, reg, SRC1);
			Move(X86_MOVI1, DST, reg);
		}
		break;

	case I2: case U2:
		if (SRC1->kind == SK_Constant)
		{
			Move(X86_MOVI2, DST, SRC1);
		}
		else
		{
			reg = GetWordReg();
			Move(X86_MOVI2, reg, SRC1);
			Move(X86_MOVI2, DST, reg);
		}
		break;

	case I4: case U4:
		if (SRC1->kind == SK_Constant)
		{
			Move(X86_MOVI4, DST, SRC1);
		}
		else
		{
			/**
				we try to reuse the temporary value in register.
			 */			
			AllocateReg(inst, 1);
			AllocateReg(inst, 0);
			if (SRC1->reg == NULL && DST->reg == NULL)
			{
				/**
					On X86, we can't move from mem1 to mem2.
					So we have to move from mem1 to register , and 
					then from register to mem2.
				 **/
				reg = GetReg();
				Move(X86_MOVI4, reg, SRC1);
				Move(X86_MOVI4, DST, reg);
			}
			else
			{
				Move(X86_MOVI4, DST, SRC1);
			}
		}
		ModifyVar(DST);
		break;

	default:
		assert(0);
	}
}

/**
 * Put the variable in register
 */
static Symbol PutInReg(Symbol p, int width)
{
	Symbol reg;
	int save = ASMWidth;

	if (OpndSize(p) == 8)
		width = 8;
	ASMWidth = width;
	if (p->reg != NULL){
		reg = p->reg;
		if (NeedExtend(p))
		{
			ExtendInReg(reg, IsSignedOpnd(p));
		}
		UsedRegs |= 1 << RegNo(reg);
	}
	else
	{
		reg = GetReg();
		/* TEMPLATE(X86_MOVI4,    "mov%W %1, %0") */
		Move(X86_MOVI4, reg, p);
	}
	ASMWidth = save;
	return reg;
}

/**
 * Emit assembly code for indirect move
 */
static void EmitIndirectMove(IRInst inst)
{
	Symbol reg;
	/*
	 indirect move is the same as move, except using register indirect address
	 mode for destination operand
	*/
	/* addresses are 64-bit */
	reg = PutInReg(DST, 8);
	inst->opcode = MOV;
	DST = reg->next;
	EmitMove(inst);
}

/**
 * Emit assembly code for assign
 */
/*	a+b,		a-b,	a*b,a|b, a << 4 */
static void EmitAssign(IRInst inst)
{
	int code;
	int tcode= TypeCode(inst->ty);


	assert(DST->kind == SK_Temp);

	if (tcode == F4 || tcode == F8)
	{
		EmitX87Assign(inst, tcode);
		return;
	}

	assert(tcode == I4 || tcode == U4);

	code = ASM_CODE(inst->opcode, tcode);
	if (ASMWidth == 8 && code != X86_DIVI4 && code != X86_DIVU4 && code != X86_MODI4
		&& code != X86_MODU4 && code != X86_MULU4)
	{
		/* for shift instructions, see below */
		if (code != X86_LSHI4 && code != X86_LSHU4 && code != X86_RSHI4 && code != X86_RSHU4)
		{
			PrepareSrc(inst, 1);
			PrepareSrc(inst, 2);
		}
	}

	switch (code)
	{
	case X86_DIVI4:
	case X86_DIVU4:
	case X86_MODI4:
	case X86_MODU4:
	case X86_MULU4:
		/**
			c = b / a;	
					movl b, %eax
					cdq
					idivl a
					movl %eax, -4(%ebp)
					movl -4(%ebp), %eax
					movl %eax, c
		 */
		if (SRC1->reg == X86Regs[EAX])
		{
			if (NeedExtend(SRC1))
				ExtendInReg(X86Regs[EAX], IsSignedOpnd(SRC1));
			SRC1->needwb = 0;
			SpillReg(X86Regs[EAX]);
		}
		else
		{
			SpillReg(X86Regs[EAX]);
			Move(X86_MOVI4, X86Regs[EAX], SRC1);
		}
		SpillReg(X86Regs[EDX]);
		UsedRegs = 1 << EAX | 1 << EDX;
		if (SRC2->kind == SK_Constant)
		{
			/* Because "idivl $10" is illegal */
			Symbol reg = GetReg();

			Move(X86_MOVI4, reg, SRC2);
			SRC2 = reg;
		}
		else
		{
			PrepareSrc(inst, 2);
			AllocateReg(inst, 2);
		}
		
		/**
			We are sure that dst is a temporary,
			its content is in EAX or EDX
		 */		
		PutASMCode(code, inst->opds);		
		if (code == X86_MODI4 || code == X86_MODU4){
			AddVarToReg(X86Regs[EDX],DST);
		}else{
			AddVarToReg(X86Regs[EAX],DST);
		}
		break;

	case X86_LSHI4:
	case X86_LSHU4:
	case X86_RSHI4:
	case X86_RSHU4:
		AllocateReg(inst, 1);
		if (SRC2->kind != SK_Constant)
		{
			if (SRC2->reg != X86Regs[ECX])
			{
				/* only %cl is used as shift count */
				int save = ASMWidth;

				SpillReg(X86Regs[ECX]);
				ASMWidth = 4;
				Move(X86_MOVI4, X86Regs[ECX], SRC2);
				ASMWidth = save;
			}
			/**
				The following assembly code is illegal:
				Error: operand type mismatch for `shl'
					shll %ecx, %eax
				So we use %cl here.
					shll %cl, %eax
			 */
			SRC2 = X86ByteRegs[ECX];
			UsedRegs = 1 << ECX;
		}
		PrepareSrc(inst, 1);
		goto put_code;

	case X86_NEGI4:
	case X86_NEGU4:
	case X86_BCOMI4:
	case X86_BCOMU4:
		AllocateReg(inst, 1);
		goto put_code;

	default:
		AllocateReg(inst, 1);
		AllocateReg(inst, 2);

put_code:
		AllocateReg(inst, 0);
		
		assert(DST->reg != NULL);		
		
		if (DST->reg != SRC1->reg)
		{
			Move(X86_MOVI4, DST, SRC1);
		}
		PutASMCode(code, inst->opds);
		break;
	}
	ModifyVar(DST);
}
/**
	 double c = 9.87;
	 double d;
	 int a = 50;char b = 'x';
	 
	 int main(){
		 a = (int)c;
		 printf("%d \n",a);
		 a = (int)(c+1.23);
		 b = (char)(c+1.23);
		 printf("%d %d .\n",a,b);
		 d = c + 1.23;
		 c = (double)((float)(c+1.23))+(c+1.23);
		 printf("%f\n",c);
		 return 0;
	 }

 */
static void EmitCast(IRInst inst)
{
	Symbol dst, reg;
	int code;

	dst = DST;
	/*
	  this assertion fails, because TypeCast is not treated as common subexpression in UCC.
	 assert(DST->kind == SK_Temp);		...>>  See TryAddValue(..)
	*/
	reg = NULL;
	code = inst->opcode + X86_EXTI1 - EXTI1;
	switch (code)
	{
	case X86_EXTI1:
	case X86_EXTI2:
	case X86_EXTU1:
	case X86_EXTU2:
		assert(TypeCode(inst->ty) == I4 );
		AllocateReg(inst, 0);
		if (DST->reg == NULL)
		{
			DST = GetReg();
		}		
		PutASMCode(code, inst->opds);
		/*
			If dst != DST, then the original destination is not temporary,
			we mov the value in register to the named variable.	
		*/
		if (dst != DST)
		{
			Move(X86_MOVI4, dst, DST);
		}		
		break;

	case X86_TRUI1:		/* truncate I4/U4 ---------->  I1		*/
		assert(TypeCode(SRC1->ty) == I4 || TypeCode(SRC1->ty) == U4);

		if (SRC1->reg != NULL)
		{
			reg = X86ByteRegs[SRC1->reg->val.i[0]];
		}
		if (reg == NULL)
		{
			reg = GetByteReg();
			Move(X86_MOVI4, X86Regs[reg->val.i[0]], SRC1);
		}
		Move(X86_MOVI1, DST, reg);
		break;

	case X86_TRUI2:		/* truncate I4/U4 ---------->  I2 */

		assert(TypeCode(SRC1->ty) == I4 || TypeCode(SRC1->ty) == U4);

		if (SRC1->reg != NULL)
		{
			reg = X86WordRegs[SRC1->reg->val.i[0]];
		}
		if (reg == NULL)
		{
			reg = GetWordReg();
			Move(X86_MOVI4, X86Regs[reg->val.i[0]], SRC1);
		}
		Move(X86_MOVI2, DST, reg);
		break;
	/**
		Warning:
			There is not X86_CVTI1F4/X86_CVTU1F4/X86_CVTI2F4/X86_CVTU2F4
			Because the actual work is done by 2 steps:
				
			For example:
			
			char ch = 'a';
			double d;
			int main(){
				d = (double)ch;
				return 0;
			}
			-------------------------------
			function main
			t0 = (int)(char)ch;		-----------EXTI1
			d = (double)(int)t0;	-----------CVTI4F8
			return 0;
			ret
			-----------------------------------
			 movsbl ch, %eax		-----------EXTI1
			 
			 pushl %eax			-----------CVTI4F8
			 fildl (%esp)
			 fstpl d
			 
			 movl $0, %eax

	 */
	case X86_CVTI4F4:
	case X86_CVTI4F8:
	case X86_CVTU4F4:
	case X86_CVTU4F8:	
		assert(X87Top != DST);
		if (OpndSize(SRC1) == 8)
		{
			/* long/unsigned long/pointer ---> float/double */
			code = code - X86_CVTI4F4 + X86_CVTI8F4;
			ASMWidth = 8;
		}
		else
		{
			ASMWidth = 4;
		}
		/**
			 TEMPLATE(X86_CVTI4F4,	"pushl %1;fildl (%%esp);fstps %0")
			TEMPLATE(X86_CVTI4F8,  "pushl %1;fildl (%%esp);fstpl %0")
			TEMPLATE(X86_CVTU4F4,  "pushl $0;pushl %1;fildq (%%esp);fstps %0")
			TEMPLATE(X86_CVTU4F8,  "pushl $0;pushl %1;fildq (%%esp);fstpl %0")
		 */
		PutASMCode(code, inst->opds);
		break;

	default:
		/**
			Because the following PutASMCode(...) doesn't check X87 TOP,
			so we have to save it here.
		 */
		SaveX87Top();
		if(code != X86_CVTF4 && code != X86_CVTF8){
			/**
				CVTF4I4,CVTF4U4,CVTF8I4,CVTF8U4
				The assembly code in x86linux.tpl use EAX to store
				the casted result.				
			 */
			assert(code == X86_CVTF4I4 || code == X86_CVTF4U4
					|| code == X86_CVTF8I4 || code == X86_CVTF8U4 ); 
			SpillReg(X86Regs[EAX]);
			AllocateReg(inst, 0);
			if (ASMWidth == 8 && code == X86_CVTF4U4)
				code = X86_CVTF4U8;
			else if (ASMWidth == 8 && code == X86_CVTF8U4)
				code = X86_CVTF8U8;
			PutASMCode(code, inst->opds);
			/**
				(DST->reg && DST->reg != X86Regs[EAX]) :
					DST is a temporary and allocated in another register other than EAX,
				DST->reg == NULL
					DST is global/static/local variable
			 */
			if ((DST->reg && DST->reg != X86Regs[EAX]) || DST->reg == NULL){
				Move(X86_MOVI4, DST, X86Regs[EAX]);
			}			
		}else{
			PutASMCode(code, inst->opds); 
		}
		/* we have touched the X87top in the last statement; mark it invalid explicitely. */
		X87Top = NULL;
		break;
	}
	ModifyVar(dst);

}
/*	a++	, float/double is also done here.	 */
static void EmitInc(IRInst inst)
{
	/**
		 TEMPLATE(X86_INCI1,	"incb %0")
		 TEMPLATE(X86_INCU1,	"incb %0")
		 TEMPLATE(X86_INCI2,	"incw %0")
		 TEMPLATE(X86_INCU2,	"incw %0")				 
		 TEMPLATE(X86_INCI4,	"incl %0")
		 TEMPLATE(X86_INCU4,	"incl %0")
		 TEMPLATE(X86_INCF4,	"fld1;fadds %0;fstps %0")
	 */
	PutASMCode(X86_INCI1 + TypeCode(inst->ty), inst->opds);
}
/*	a-- */
static void EmitDec(IRInst inst)
{
	/* PRINT_CUR_IRInst(inst); */
	PutASMCode(X86_DECI1 + TypeCode(inst->ty), inst->opds);
}

static void EmitBranch(IRInst inst)
{
	int tcode = TypeCode(inst->ty);
	BBlock p = (BBlock)DST;
	/**
		We make the inst->opds[0] to a SK_Lable here.
	 */
	DST = p->sym;
	if (tcode == F4 || tcode == F8)
	{
		/*  see examples/cfg/crossBB.c */
		ClearRegs();
		EmitX87Branch(inst, tcode);
		return;
	}

	assert(tcode >= I4);
	
	if (ASMWidth == 8)
	{
		PrepareSrc(inst, 1);
		if (SRC2)
			PrepareSrc(inst, 2);
	}
	if (SRC2)
	{
		if (SRC2->kind != SK_Constant)
		{
			SRC1 = PutInReg(SRC1, ASMWidth);
		}
	}

	SRC1->ref--;
	if (SRC1->reg != NULL)
		SRC1 = SRC1->reg;
	if (SRC2)
	{
		SRC2->ref--;
		if (SRC2->reg != NULL)
			SRC2 = SRC2->reg;
	}
	ClearRegs();
	PutASMCode(ASM_CODE(inst->opcode, tcode), inst->opds);
}
/**
	(1)	the target of Jump is a BBlock, not Variable.
		So no DST->ref -- here.
	(2)  X87 top is saved in EmitBlock(),
		because Jump must be the last IL in a basic 
		block.
 */
static void EmitJump(IRInst inst)
{
	BBlock p = (BBlock)DST;

	DST = p->sym;
	assert(DST->kind == SK_Label);
	ClearRegs();
	PutASMCode(X86_JMP, inst->opds); 
}
/**
	 switch(a){
		 case 1:
			 a = 100;
			 break;
		 case 2:
			 a = 200;
			 break;  
		 case 3:	 
			 a = 300;
			 break;
	 }
	 
	IRinst	goto (BB0,BB1,BB2,)[t0];	 ---------------  ijmp	 21 

			SRC1--------------t0
			DST	--------------[BB0,BB1,BB2,NULL]
	 ----------------------------------------------------------------
	 .data
	 swtchTable1:	 .long	 .BB0	----------	DefineAddress()
				 .long	 .BB1
				 .long	 .BB2
				 
	 .text
	 
		 jmp *swtchTable1(,%eax,4)

 */
static void EmitIndirectJump(IRInst inst)
{
	BBlock *p;
	Symbol swtch;
	int len;
	Symbol reg;

	
	SRC1->ref--;
	p = (BBlock *)DST;
	/* the index is used in a 64-bit address */
	reg = PutInReg(SRC1, 8);

	PutString("\n");
	Segment(DATA);

	CALLOC(swtch);
	swtch->kind = SK_Variable;
	swtch->ty = T(POINTER);
	swtch->name = FormatName("swtchTable%d", SwitchTableNum++);
	swtch->sclass = TK_STATIC;
	swtch->level = 0;
	DefineGlobal(swtch);

	DST = swtch;
	len = strlen(DST->aname);
	/* PRINT_DEBUG_INFO(("%s ",DST->aname)); */
	while (*p != NULL)
	{
		DefineAddress((*p)->sym);
		PutString("\n");
		LeftAlign(ASMFile, len);
		PutString("\t");
		p++;
	}
	PutString("\n");

	Segment(CODE);

	SRC1 = reg;
	ClearRegs();
	/* TEMPLATE(X86_IJMP,     "jmp *%0(,%1,8)") */
	ASMWidth = 8;
	PutASMCode(X86_IJMP, inst->opds);
}
/**
	See TranslateReturnStatement()							
	(1) The actual return action is done by Jumping to exitBB.
	(2) EmitReturn() here is just preparing the return value.
 */
static void EmitReturn(IRInst inst)
{
	Type ty = inst->ty;

	if (IsRealType(ty))
	{		
		/* x86-64: floating point value is returned in %xmm0 */
		int tcode = TypeCode(ty);

		if (X87Top == DST)
		{
			/* write the x87 top back to its memory */
			PutASMCode(X86_STF4 + tcode - F4, inst->opds);
			DST->needwb = 0;
		}
		else
		{
			SaveX87Top();
		}
		PutASMCode(tcode == F4 ? X86_RETF4 : X86_RETF8, inst->opds);
		X87Top = NULL;
		return;
	}
	/**
		see EmitFunction() and EmitCall()
	 */
	if (IsRecordType(ty) && IsNormalRecord(ty))
	{
		inst->opcode = IMOV;
		SRC1 = DST;
		/* see  EmitFunction() */
		DST = FSYM->params;
		/* The actual work is done in EmitMoveBlock() */
		EmitIndirectMove(inst);
		return;
	}
	/**
		We don't need to  call SpillReg(...) for EAX and EDX here.
		because in UCC, register only contains value for temporaries.
		When we return from function,these temporaries is not needed
		any more.
	 */
	switch (ty->size)
	{
	case 1:
		Move(X86_MOVI1, X86ByteRegs[EAX], DST);
		break;

	case 2:
		Move(X86_MOVI2, X86WordRegs[EAX], DST);
		break;

	case 4:
	case 8:
		/**
			int/long/pointer, or struct of 4/8 bytes, are returned in %eax/%rax
		 */
		ASMWidth = ty->size;
		if (DST->reg != X86Regs[EAX] || NeedExtend(DST))
		{
			Move(X86_MOVI4, X86Regs[EAX], DST);
		}
		break;

	default:
		assert(0);
	}
}

/**
	Classify an argument/parameter according to System V AMD64 ABI.
	Records are always passed in memory by UCC.
 */
static int ClassifyArg(Type ty, int *nint, int *nflt)
{
	if (IsRealType(ty))
	{
		if (*nflt < FLT_ARG_REGS)
		{
			(*nflt)++;
			return ARG_FLT;
		}
		return ARG_MEM;
	}
	if (IsRecordType(ty) || ty->size > 8)
		return ARG_MEM;
	if (*nint < INT_ARG_REGS)
	{
		(*nint)++;
		return ARG_INT;
	}
	return ARG_MEM;
}

static void PushArgument(Symbol p, Type ty)
{
	int tcode = TypeCode(ty);
	/**
		We call SaveX87Top() in EmitBBlock() when it is "EmitCall()".
		In fact, when "p == X87Top",
		we can generate more efficient code here.
		Every argument occupies 8 bytes (or a multiple of 8 bytes) on stack.
	 */
	if (tcode == F4)
	{
		PutASMCode(X86_PUSHF4, &p);
	}
	else if (tcode == F8)
	{
		PutASMCode(X86_PUSHF8, &p);
	}
	else if (tcode == B)
	{
		Symbol opds[3];

		SpillReg(X86Regs[ESI]);
		SpillReg(X86Regs[EDI]);
		SpillReg(X86Regs[ECX]);
		opds[0] = p;
		opds[1] = IntConstant(ty->size);
		opds[2] = IntConstant(ALIGN(ty->size, STACK_ALIGN_SIZE));
		PutASMCode(X86_PUSHB, opds);
	}
	else if (p->kind == SK_Function)
	{
		Print("\tpushq $%s\n", p->name);
	}
	else if (p->kind == SK_Constant || p->reg != NULL || OpndSize(p) == 8)
	{
		ASMWidth = 8;
		if (p->reg != NULL && NeedExtend(p))
		{
			ExtendInReg(p->reg, IsSignedOpnd(p));
		}
		PutASMCode(X86_PUSH, &p);
	}
	else
	{
		/* char/short/int in memory */
		int size = OpndSize(p);
		char *s = ASMOperand(p, 4);
		int sign = IsSignedOpnd(p);

		if (size == 1)
			Print("\t%s %s, %%r11d\n", sign ? "movsbl" : "movzbl", s);
		else if (size == 2)
			Print("\t%s %s, %%r11d\n", sign ? "movswl" : "movzwl", s);
		else if (sign)
			Print("\tmovslq %s, %%r11\n", s);
		else
			Print("\tmovl %s, %%r11d\n", s);
		Print("\tpushq %%r11\n");
	}
}

/**
	va_start(ap, last) is defined as __ucc_va_start(ap) in stdarg.h.
	Copy the va_list prototype built by the prologue of current variadic function to ap.
 */
static void EmitVaStart(IRInst inst)
{
	Vector args = (Vector)SRC2;
	ILArg arg;
	Symbol reg;
	int i;

	assert(LEN(args) == 1);
	arg = GET_ITEM(args, 0);
	reg = PutInReg(arg->sym, 8);
	if (arg->sym->kind != SK_Function) arg->sym->ref--;
	for (i = 0; i < VA_LIST_SIZE; i += 8)
	{
		Print("\tmovq %d(%%rbp), %%r11\n", VaListOffset + i);
		Print("\tmovq %%r11, %d(%s)\n", i, RegName(RegNo(reg), 8));
	}
}

/**
	DST:
			return value
	SRC1:
			function name
	SRC2:
			arguments_list

	System V AMD64 calling convention:
	(1) the first 6 integer/pointer arguments are passed in %rdi, %rsi, %rdx, %rcx, %r8, %r9;
	(2) the first 8 floating point arguments are passed in %xmm0 - %xmm7;
	(3) the others are pushed on stack from right to left;
	(4) %rsp must be 16-byte aligned before "call";
	(5) %al is the number of SSE registers used, for variadic functions.

	All the arguments are evaluated and pushed on stack first, then
	the register arguments are popped into the corresponding registers.
*/
static void EmitCall(IRInst inst)
{
	Vector args;
	ILArg arg;
	Type rty;
	int i, stksize, nint, nflt, k;
	int *classes;
	int recvaddr = 0;

	args = (Vector)SRC2;
	stksize = 0;
	rty = inst->ty;

	if (SRC1->kind == SK_Function && strcmp(SRC1->name, "__ucc_va_start") == 0)
	{
		EmitVaStart(inst);
		return;
	}

	nint = nflt = 0;
	if (IsRecordType(rty) && IsNormalRecord(rty))
	{
		/* the hidden pointer to the receiver is the first argument */
		recvaddr = 1;
		nint = 1;
	}
	classes = HeapAllocate(CurrentHeap, (LEN(args) + 1) * sizeof(int));
	for (i = 0; i < LEN(args); ++i)
	{
		arg = GET_ITEM(args, i);
		classes[i] = ClassifyArg(arg->ty, &nint, &nflt);
		if (classes[i] == ARG_MEM)
		{
			stksize += ALIGN(arg->ty->size, STACK_ALIGN_SIZE);
		}
	}
	/* keep %rsp 16-byte aligned at the call */
	if (stksize % 16 != 0)
	{
		Symbol p = IntConstant(8);

		PutASMCode(X86_EXPANDF, &p);
		stksize += 8;
	}
	/* stack arguments */
	for (i = LEN(args) - 1; i >= 0; --i)
	{
		arg = GET_ITEM(args, i);
		if (classes[i] != ARG_MEM)
			continue;
		PushArgument(arg->sym, arg->ty);
		if (arg->sym->kind != SK_Function) arg->sym->ref--;
	}
	/* register arguments, they will be popped into registers later */
	for (i = LEN(args) - 1; i >= 0; --i)
	{
		arg = GET_ITEM(args, i);
		if (classes[i] == ARG_MEM)
			continue;
		PushArgument(arg->sym, arg->ty);
		if (arg->sym->kind != SK_Function) arg->sym->ref--;
	}
	if (recvaddr)
	{		
		Symbol opds[2];
		
		ASMWidth = 8;
		opds[0] = GetReg();
		opds[1] = DST;
		PutASMCode(X86_ADDR, opds);
		PutASMCode(X86_PUSH, opds);
		DST = NULL;
	}
	if (SRC1->kind != SK_Function)
	{
		/* TEMPLATE(X86_LDFADDR,  "movq %1, %%r11") */
		ASMWidth = 8;
		PutASMCode(X86_LDFADDR, inst->opds);
	}
	/**
		%rax, %rcx, %rdx, %rsi, %rdi are not preserved across function calls
		in System V AMD64 ABI, %rbx is preserved.
	 */
	SpillReg(X86Regs[EAX]);
	SpillReg(X86Regs[ECX]);
	SpillReg(X86Regs[EDX]);
	SpillReg(X86Regs[ESI]);
	SpillReg(X86Regs[EDI]);

	k = 0;
	if (recvaddr)
	{
		Print("\tpopq %s\n", IntArgRegs[k++]);
	}
	nflt = 0;
	for (i = 0; i < LEN(args); ++i)
	{
		arg = GET_ITEM(args, i);
		if (classes[i] == ARG_INT)
		{
			Print("\tpopq %s\n", IntArgRegs[k++]);
		}
		else if (classes[i] == ARG_FLT)
		{
			Print("\t%s (%%rsp), %%xmm%d\n", TypeCode(arg->ty) == F4 ? "movss" : "movsd", nflt++);
			Print("\taddq $8, %%rsp\n");
		}
	}
	/* number of SSE registers used, needed by variadic functions */
	Print("\tmovl $%d, %%eax\n", nflt);

	PutASMCode(SRC1->kind == SK_Function ? X86_CALL : X86_ICALL, inst->opds);
	if(stksize != 0){
		Symbol p;
		p = IntConstant(stksize);
		PutASMCode(X86_REDUCEF, &p);
	}


	if (DST != NULL)
		DST->ref--;
	if (SRC1->kind != SK_Function) SRC1->ref--;

	if(DST == NULL){
		return;
	}


	if (IsRealType(rty))
	{
		/* TEMPLATE(X86_RECVF4,   "movss %%xmm0, %0") */
		PutASMCode(rty->categ == FLOAT ? X86_RECVF4 : X86_RECVF8, inst->opds);
		return;
	}
	
	switch (rty->size)
	{
	case 1:
		Move(X86_MOVI1, DST, X86ByteRegs[EAX]);
		break;

	case 2:
		Move(X86_MOVI2, DST, X86WordRegs[EAX]);
		break;

	case 4:
	case 8:
		ASMWidth = rty->size;
		if (IsRecordType(rty))
		{
			/* struct of 4 or 8 bytes */
			Move(X86_MOVI4, DST, X86Regs[EAX]);
			break;
		}
		AllocateReg(inst, 0);
		if (DST->reg != X86Regs[EAX])
		{
			Move(X86_MOVI4, DST, X86Regs[EAX]);
		}
		ModifyVar(DST);
		break;

	default:
		assert(0);
	}
}

static void EmitAddress(IRInst inst)
{
	assert(DST->kind == SK_Temp && SRC1->kind != SK_Temp);
	/* addresses are 64-bit */
	ASMWidth = 8;
	AllocateReg(inst, 0);
	PutASMCode(X86_ADDR, inst->opds);
	ModifyVar(DST);
}
/**
	 
	 int a;
	 int *ptr;
	 int main(){
		 ptr = &a;
		 a = *ptr;
		 return 0;
	 }
	 -----------------------
	function main
		t0 = &a;
		ptr = t0;
		t1 = *ptr;	-----------EmitDeref(...)
		a = t1;
		return 0;
		ret
	--------------------------

	 movl %eax, ptr
	 ....>>	EmitDeref(t1 = *ptr;)
	 movl ptr, %ecx	---------------	PutInReg(ptr);
	 movl (%ecx), %edx
	 
	 movl %edx, a

 */
static void EmitDeref(IRInst inst)
{
	Symbol reg;

	/* addresses are 64-bit */
	reg = PutInReg(SRC1, 8);
	inst->opcode = MOV;
	SRC1 = reg->next;
	assert(SRC1->kind == SK_IRegister);
	EmitMove(inst);
	ModifyVar(DST);
	return;
}
/**
	 int gArr[10] = {100};		--------  Not Need to EmitClear during runtime
	 int main(){
		 int lArr[20] = {200};	---------	EmitClear() to clear dynamic stack memory at run time
		 return 0;
	 }
 */
static void EmitClear(IRInst inst)
{
	int size = SRC1->val.i[0];
	Symbol p = IntConstant(0);

	switch (size)
	{
	case 1:
		Move(X86_MOVI1, DST, p);
		break;

	case 2:
		Move(X86_MOVI2, DST, p);
		break;

	case 4:
		ASMWidth = 4;
		Move(X86_MOVI4, DST, p);
		break;

	case 8:
		ASMWidth = 8;
		Move(X86_MOVI4, DST, p);
		break;

	default:
		/* TEMPLATE(X86_CLEAR,    "leaq %0, %%rdi;movq %1, %%rcx;xorl %%eax, %%eax;rep stosb") */
		SpillReg(X86Regs[EAX]);
		SpillReg(X86Regs[ECX]);
		SpillReg(X86Regs[EDI]);
		PutASMCode(X86_CLEAR, inst->opds);
		break;
	}
}

static void EmitNOP(IRInst inst)
{
	assert(0);
}
/**
	OPCODE(IJMP,    "ijmp",                 IndirectJump)
	OPCODE(INC,     "++",                   Inc)
	OPCODE(DEC,     "--",                   Dec)
	OPCODE(ADDR,    "&",                    Address)
	OPCODE(DEREF,   "*",                    Deref)
	OPCODE(EXTI1,   "(int)(char)",          Cast)
	OPCODE(EXTU1,   "(int)(unsigned char)", Cast)
 */
static void (* Emitter[])(IRInst inst) = 
{
#define OPCODE(code, name, func) Emit##func, 
#include "opcode.h"
#undef OPCODE
};

static void EmitIRInst(IRInst inst)
{
	struct irinst instc = *inst;
	int tcode;

	/* the width of integer operations: 64-bit for long and pointer */
	ASMWidth = 4;
	if (inst->ty != NULL)
	{
		tcode = TypeCode(inst->ty);
		if ((tcode == I4 || tcode == U4) && inst->ty->size == 8)
			ASMWidth = 8;
	}
	(* Emitter[inst->opcode])(&instc);
	ASMWidth = 4;
	return;
}

static void EmitBBlock(BBlock bb)
{
	IRInst inst = bb->insth.next;

	while (inst != &bb->insth)
	{
		UsedRegs = 0;
		/**
			This bug is found by testing "Livermore loops".
			See	Line 1567 in cflops.c
			  for (k=1 ; k<=n ; k++) {
			    ox_1(k)= abs( x_1(k) - stat_1(7));	
			  }
			(1) see EmitX87Branch()
			(2) ClearRegs() are called before generating assembly jumping
				in EmitBranch()/EmitJump()/EmitIndirectJump()/EmitCall().			
			(3) SaveX87Top() is called here to keep it simple.
				For conditional-expr, temporaries are used across basic blocks.
				see examples/cfg/crossBB.c
		 */
		if( (inst->opcode >= JZ && inst->opcode <= IJMP) || (inst->opcode == CALL)){
			SaveX87Top();
		}
		/*  the kernel part of emit ASM from IR. */
		EmitIRInst(inst);
		/**
			ref is used as a factor in spilling register 
				static int SelectSpillReg(int endr)
		*/
		if (! (inst->opcode >= JZ && inst->opcode <= IJMP) &&
		    inst->opcode != CALL)
		{
			DST->ref--;
			if (SRC1 && SRC1->kind != SK_Function) SRC1->ref--;
			if (SRC2 && SRC2->kind != SK_Function) SRC2->ref--;
		}
		inst = inst->next;
	}
	ClearRegs();	
	SaveX87Top();
}
/**
	function(parameter1, parameter2, ....)

	...............
	parameter2
	parameter1 _________	20(%ebp)			
	return address			16(%ebp)
	old ebp				12(%ebp)
	ebx					8(%ebp)
	esi					4(%ebp)
	edi ______________	0(%ebp)
	local variables and temporaries		-4(%ebp)
									....
	
 */
/**
	x86-64 stack frame:

	...............
	parameter8 (stack) 	24(%rbp)
	parameter7 (stack) 	16(%rbp)
	return address		8(%rbp)
	old rbp				0(%rbp)
	rbx					-8(%rbp)
	[register save area and va_list prototype, variadic function only]
	parameters passed in registers  (copied here by the prologue)
	local variables and temporaries
	....					<---- %rsp, 16-byte aligned

	The %rbp chain is maintained, so that debuggers can unwind the stack.
 */
static int IsVariadic(FunctionSymbol fsym)
{
	FunctionType fty = (FunctionType)fsym->ty;

	return fty->sig != NULL && fty->sig->hasEllipsis;
}

static int NamedInt, NamedFlt, NamedStack;

static int LayoutFrame(FunctionSymbol fsym, int fstParamPos)
{
	Symbol p;
	int offset, stkoff;
	int nint = 0, nflt = 0;

	/* the saved %rbx */
	offset = PRESERVE_REGS * STACK_ALIGN_SIZE;
	if (IsVariadic(fsym))
	{
		offset += REG_SAVE_AREA_SIZE;
		offset += VA_LIST_SIZE;
		VaListOffset = -offset;
	}
	/**
		parameters passed on stack are above the return address,
		parameters passed in registers are copied into the frame by the prologue.
	 */
	stkoff = 2 * STACK_ALIGN_SIZE;
	p = fsym->params;
	while (p)
	{
		int size = p->ty->size == 0 ? EMPTY_OBJECT_SIZE : p->ty->size;

		if (ClassifyArg(p->ty, &nint, &nflt) == ARG_MEM)
		{
			AsVar(p)->offset = stkoff;
			stkoff += ALIGN(size, STACK_ALIGN_SIZE);
		}
		else
		{
			offset += STACK_ALIGN_SIZE;
			AsVar(p)->offset = -offset;
		}
		p = p->next;
	}
	NamedInt = nint;
	NamedFlt = nflt;
	NamedStack = stkoff;

	/**
		SK_Temp/SK_Variable are in fsym->locals.
		In fact, some SK_Temp are allocated to register,
		but UCC always keep their stack position when the 
		function is active. Of course , this cause a waste of 
		stack memory, but it made the management of temporaries
		simple.
	 */
	p = fsym->locals;
	while (p)
	{
		if (p->ref == 0)
			goto next;
		
	
		/* for empty struct object or array of empty struct object */
		if(p->ty->size == 0){
			offset += ALIGN(EMPTY_OBJECT_SIZE, STACK_ALIGN_SIZE);		
		}else{
			offset += ALIGN(p->ty->size, STACK_ALIGN_SIZE);	
		}
		AsVar(p)->offset = -offset;
		/* PRINT_DEBUG_INFO((" offset = %d, name = %s ",AsVar(p)->offset,AsVar(p)->name)); */
next:
		p = p->next;
	}
	/**
		%rsp is 16-byte aligned after "pushq %rbp",
		the size of frame below %rbp must be multiple of 16.
	 */
	offset = ALIGN(offset, 16);
	/* "pushq %rbx" has allocated 8 bytes */
	return offset - PRESERVE_REGS * STACK_ALIGN_SIZE;
}

static void EmitPrologue(FunctionSymbol fsym, int stksize)
{
	Symbol p;
	int nint = 0, nflt = 0, i;

	/**
	 * regardless of the actual register usage, always save the preserved register %rbx
	 */
	PutASMCode(X86_PROLOGUE, NULL);
	if (stksize != 0)
	{
		Symbol sym = IntConstant(stksize);
		/* TEMPLATE(X86_EXPANDF,  "subq %0, %%rsp") */
		PutASMCode(X86_EXPANDF, &sym);
	}
	if (IsVariadic(fsym))
	{
		/**
			register save area:
				%rdi, %rsi, %rdx, %rcx, %r8, %r9, %xmm0 - %xmm7
			va_list prototype:
				unsigned gp_offset, fp_offset;
				void *overflow_arg_area, *reg_save_area;
		 */
		int area = VaListOffset + VA_LIST_SIZE;

		for (i = 0; i < INT_ARG_REGS; i++)
		{
			Print("\tmovq %s, %d(%%rbp)\n", IntArgRegs[i], area + i * 8);
		}
		for (i = 0; i < FLT_ARG_REGS; i++)
		{
			Print("\tmovsd %%xmm%d, %d(%%rbp)\n", i, area + INT_ARG_REGS * 8 + i * 16);
		}
		Print("\tmovl $%d, %d(%%rbp)\n", NamedInt * 8, VaListOffset);
		Print("\tmovl $%d, %d(%%rbp)\n", INT_ARG_REGS * 8 + NamedFlt * 16, VaListOffset + 4);
		Print("\tleaq %d(%%rbp), %%r11\n", NamedStack);
		Print("\tmovq %%r11, %d(%%rbp)\n", VaListOffset + 8);
		Print("\tleaq %d(%%rbp), %%r11\n", area);
		Print("\tmovq %%r11, %d(%%rbp)\n", VaListOffset + 16);
	}
	/* copy register parameters into the frame */
	p = fsym->params;
	while (p)
	{
		switch (ClassifyArg(p->ty, &nint, &nflt))
		{
		case ARG_INT:
			Print("\tmovq %s, %d(%%rbp)\n", IntArgRegs[nint - 1], AsVar(p)->offset);
			break;

		case ARG_FLT:
			Print("\t%s %%xmm%d, %d(%%rbp)\n", TypeCode(p->ty) == F4 ? "movss" : "movsd",
				nflt - 1, AsVar(p)->offset);
			break;
		}
		p = p->next;
	}
}

static void EmitEpilogue(int stksize)
{
	PutASMCode(X86_EPILOGUE, NULL);
}

void EmitFunction(FunctionSymbol fsym)
{
	BBlock bb;
	Type rty;
	int stksize;

	FSYM = fsym;
	if (fsym->sclass != TK_STATIC)
	{
		Export((Symbol)fsym);
	}
	/* symbol type and size let debuggers find function boundaries */
	Print(".type\t%s, @function\n", fsym->name);
	DefineLabel((Symbol)fsym);

	rty = fsym->ty->bty;
	/**
		 typedef struct{
			 int arr[10];	...>> or char arr[3];
		 }Data;
		 
		 
		 Data GetData(void){	-------------->  void GetData(Date * implicit)
			 Data dt;
			 return dt;
		 }
		 see	EmitReturn(IRInst inst)
		 Here:
		 	add a implicite T(POINTER) parameter.
	 */
	if (IsRecordType(rty) && IsNormalRecord(rty))
	{
		VariableSymbol p;
		/**
			We just add an formal parameter to act as placeholder,
			in order to let LayoutFrame allocate stack space for it.
			The actual work is done by EmitCall()
		 */
		CALLOC(p);
		p->kind = SK_Variable;
		p->name = "recvaddr";
		p->ty = T(POINTER);
		p->level = 1;
		p->sclass = TK_AUTO;
		
		p->next = fsym->params;
		fsym->params = (Symbol)p;
	}

	stksize = LayoutFrame(fsym, PRESERVE_REGS + 1);
	/**
		main:
		pushq %rbp
		movq %rsp, %rbp
		pushq %rbx
		subq $40, %rsp
	 */
	EmitPrologue(fsym, stksize);

	bb = fsym->entryBB;
	while (bb != NULL)
	{	
		/* to show all basic blocks */
		DefineLabel(bb->sym);
		EmitBBlock(bb);
		bb = bb->next;
	}
	/**
		movq -8(%rbp), %rbx
		leave
		ret
	 */
	EmitEpilogue(stksize);
	Print(".size\t%s, .-%s\n", fsym->name, fsym->name);
	PutString("\n");
}
/*  store register value to variable */
void StoreVar(Symbol reg, Symbol v)
{
	/*
	 TEMPLATE(X86_MOVI4,    "mov%W %1, %0")
	*/
	int save = ASMWidth;

	/* the register holds a 64-bit value when v is long or pointer */
	ASMWidth = (v->ty != NULL && v->ty->size == 8) ? 8 : 4;
	Move(X86_MOVI4, v, reg);
	ASMWidth = save;
}

