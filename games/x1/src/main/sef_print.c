#include "common.h"
#include "main/sef_print.h"

#define va_start(ap, last) ((ap) = (va_list)__builtin_next_arg(last) - (8 - __builtin_args_info(2)) * 8)
#define va_end(ap) ((void)0)

typedef char *va_list;

extern const char x1_tracePrintFormat[];
extern int printf(const char *format, ...);
extern int vsprintf(char *buffer, const char *format, va_list args);

const char x1_tracePrintFormat[8] = "%s\n";

int x1_vmDebugMask = 0;

const char x1_sdvOpNameJsrW[8] = "jsr_w";

const char x1_sdvOpNameGotoW[8] = "goto_w";

const char x1_sdvOpNameIfnull[8] = "ifnull";

const char x1_sdvOpNameWide[8] = "wide";

const char x1_sdvOpNameAthrow[8] = "athrow";

const char x1_sdvOpNameNew[8] = "new";

const char x1_sdvOpNameUnknown[4] = "\?\?\?";

const char x1_sdvOpNameReturn[8] = "return";

const char x1_sdvOpNameAreturn[8] = "areturn";

const char x1_sdvOpNameDreturn[8] = "dreturn";

const char x1_sdvOpNameFreturn[8] = "freturn";

const char x1_sdvOpNameLreturn[8] = "lreturn";

const char x1_sdvOpNameIreturn[8] = "ireturn";

const char x1_sdvOpNameRet[8] = "ret";

const char x1_sdvOpNameJsr[8] = "jsr";

const char x1_sdvOpNameGoto[8] = "goto";

const char x1_sdvOpNameIfle[8] = "ifle";

const char x1_sdvOpNameIfgt[8] = "ifgt";

const char x1_sdvOpNameIfge[8] = "ifge";

const char x1_sdvOpNameIflt[8] = "iflt";

const char x1_sdvOpNameIfne[8] = "ifne";

const char x1_sdvOpNameIfeq[8] = "ifeq";

const char x1_sdvOpNameDcmpg[8] = "dcmpg";

const char x1_sdvOpNameDcmpl[8] = "dcmpl";

const char x1_sdvOpNameFcmpg[8] = "fcmpg";

const char x1_sdvOpNameFcmpl[8] = "fcmpl";

const char x1_sdvOpNameLcmp[8] = "lcmp";

const char x1_sdvOpNameD2f[8] = "d2f";

const char x1_sdvOpNameD2l[8] = "d2l";

const char x1_sdvOpNameD2i[8] = "d2i";

const char x1_sdvOpNameF2d[8] = "f2d";

const char x1_sdvOpNameF2l[8] = "f2l";

const char x1_sdvOpNameF2i[8] = "f2i";

const char x1_sdvOpNameL2d[8] = "l2d";

const char x1_sdvOpNameL2f[8] = "l2f";

const char x1_sdvOpNameL2i[8] = "l2i";

const char x1_sdvOpNameI2d[8] = "i2d";

const char x1_sdvOpNameI2f[8] = "i2f";

const char x1_sdvOpNameI2l[8] = "i2l";

const char x1_sdvOpNameIinc[8] = "iinc";

const char x1_sdvOpNameLxor[8] = "lxor";

const char x1_sdvOpNameIxor[8] = "ixor";

const char x1_sdvOpNameLor[8] = "lor";

const char x1_sdvOpNameIor[8] = "ior";

const char x1_sdvOpNameLand[8] = "land";

const char x1_sdvOpNameIand[8] = "iand";

const char x1_sdvOpNameLushr[8] = "lushr";

const char x1_sdvOpNameIushr[8] = "iushr";

const char x1_sdvOpNameLshr[8] = "lshr";

const char x1_sdvOpNameIshr[8] = "ishr";

const char x1_sdvOpNameLshl[8] = "lshl";

const char x1_sdvOpNameIshl[8] = "ishl";

const char x1_sdvOpNameDneg[8] = "dneg";

const char x1_sdvOpNameFneg[8] = "fneg";

const char x1_sdvOpNameLneg[8] = "lneg";

const char x1_sdvOpNameIneg[8] = "ineg";

const char x1_sdvOpNameDrem[8] = "drem";

const char x1_sdvOpNameFrem[8] = "frem";

const char x1_sdvOpNameLrem[8] = "lrem";

const char x1_sdvOpNameIrem[8] = "irem";

const char x1_sdvOpNameDdiv[8] = "ddiv";

const char x1_sdvOpNameFdiv[8] = "fdiv";

const char x1_sdvOpNameLdiv[8] = "ldiv";

const char x1_sdvOpNameIdiv[8] = "idiv";

const char x1_sdvOpNameDmul[8] = "dmul";

const char x1_sdvOpNameFmul[8] = "fmul";

const char x1_sdvOpNameLmul[8] = "lmul";

const char x1_sdvOpNameImul[8] = "imul";

const char x1_sdvOpNameDsub[8] = "dsub";

const char x1_sdvOpNameFsub[8] = "fsub";

const char x1_sdvOpNameLsub[8] = "lsub";

const char x1_sdvOpNameIsub[8] = "isub";

const char x1_sdvOpNameDadd[8] = "dadd";

const char x1_sdvOpNameFadd[8] = "fadd";

const char x1_sdvOpNameLadd[8] = "ladd";

const char x1_sdvOpNameIadd[8] = "iadd";

const char x1_sdvOpNameSwap[8] = "swap";

const char x1_sdvOpNameDup2X2[8] = "dup2_x2";

const char x1_sdvOpNameDup2X1[8] = "dup2_x1";

const char x1_sdvOpNameDup2[8] = "dup2";

const char x1_sdvOpNameDupX2[8] = "dup_x2";

const char x1_sdvOpNameDupX1[8] = "dup_x1";

const char x1_sdvOpNameDup[8] = "dup";

const char x1_sdvOpNamePop2[8] = "pop2";

const char x1_sdvOpNamePop[8] = "pop";

const char x1_sdvOpNameSastore[8] = "sastore";

const char x1_sdvOpNameCastore[8] = "castore";

const char x1_sdvOpNameBastore[8] = "bastore";

const char x1_sdvOpNameAastore[8] = "aastore";

const char x1_sdvOpNameDastore[8] = "dastore";

const char x1_sdvOpNameFastore[8] = "fastore";

const char x1_sdvOpNameLastore[8] = "lastore";

const char x1_sdvOpNameIastore[8] = "iastore";

const char x1_sdvOpNameAstore[8] = "astore";

const char x1_sdvOpNameDstore[8] = "dstore";

const char x1_sdvOpNameFstore[8] = "fstore";

const char x1_sdvOpNameLstore[8] = "lstore";

const char x1_sdvOpNameIstore[8] = "istore";

const char x1_sdvOpNameSaload[8] = "saload";

const char x1_sdvOpNameCaload[8] = "caload";

const char x1_sdvOpNameBaload[8] = "baload";

const char x1_sdvOpNameAaload[8] = "aaload";

const char x1_sdvOpNameDaload[8] = "daload";

const char x1_sdvOpNameFaload[8] = "faload";

const char x1_sdvOpNameLaload[8] = "laload";

const char x1_sdvOpNameIaload[8] = "iaload";

const char x1_sdvOpNameAload3[8] = "aload_3";

const char x1_sdvOpNameAload2[8] = "aload_2";

const char x1_sdvOpNameAload1[8] = "aload_1";

const char x1_sdvOpNameAload0[8] = "aload_0";

const char x1_sdvOpNameDload3[8] = "dload_3";

const char x1_sdvOpNameDload2[8] = "dload_2";

const char x1_sdvOpNameDload1[8] = "dload_1";

const char x1_sdvOpNameDload0[8] = "dload_0";

const char x1_sdvOpNameFload3[8] = "fload_3";

const char x1_sdvOpNameFload2[8] = "fload_2";

const char x1_sdvOpNameFload1[8] = "fload_1";

const char x1_sdvOpNameFload0[8] = "fload_0";

const char x1_sdvOpNameLload3[8] = "lload_3";

const char x1_sdvOpNameLload2[8] = "lload_2";

const char x1_sdvOpNameLload1[8] = "lload_1";

const char x1_sdvOpNameLload0[8] = "lload_0";

const char x1_sdvOpNameIload3[8] = "iload_3";

const char x1_sdvOpNameIload2[8] = "iload_2";

const char x1_sdvOpNameIload1[8] = "iload_1";

const char x1_sdvOpNameIload0[8] = "iload_0";

const char x1_sdvOpNameAload[8] = "aload";

const char x1_sdvOpNameDload[8] = "dload";

const char x1_sdvOpNameFload[8] = "fload";

const char x1_sdvOpNameLload[8] = "lload";

const char x1_sdvOpNameIload[8] = "iload";

const char x1_sdvOpNameLdc2w[8] = "ldc2w";

const char x1_sdvOpNameLdc2[8] = "ldc2";

const char x1_sdvOpNameLdc1[8] = "ldc1";

const char x1_sdvOpNameSipush[8] = "sipush";

const char x1_sdvOpNameBipush[8] = "bipush";

const char x1_sdvOpNameNop[8] = "nop";

/* Formats its arguments like printf and prints the text followed by a newline. */
void x1_tracePrint(const char *format, ...) {
    va_list args;
    char buffer[0x100];

    va_start(args, format);
    vsprintf(buffer, format, args);
    printf(x1_tracePrintFormat, buffer);
    va_end(args);
}

/*
 * Exported debug entry points with empty bodies. Their argument lists are not
 * recovered, so they keep unspecified parameter lists.
 */
void x1_sefPrintVector() {}

void x1_sefPrintMatrix() {}
