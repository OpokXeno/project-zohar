/* Bytecode decoding for the script machine's class files (a subset of the Java virtual machine
 * instruction set). The offline script reader and the debug panels decode with the same table.
 *
 * All instruction operands in the code are big-endian. */
#ifndef ZOHAR_ZBC_H
#define ZOHAR_ZBC_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

typedef enum ZbcOperand {
    ZBC_NONE,
    ZBC_LOCAL,      /* u1 local index */
    ZBC_BYTE,       /* s1 value */
    ZBC_SHORT,      /* s2 value */
    ZBC_CONST1,     /* u1 constant index */
    ZBC_CONST2,     /* u2 constant index */
    ZBC_BRANCH,     /* s2 offset */
    ZBC_BRANCH4,    /* s4 offset */
    ZBC_IINC,       /* u1 local, s1 step */
    ZBC_ATYPE,      /* u1 primitive type */
    ZBC_TABLE,      /* tableswitch */
    ZBC_LOOKUP,     /* lookupswitch */
    ZBC_INTERFACE,  /* u2 constant index, count, zero */
    ZBC_MULTIARRAY, /* u2 constant index, dimensions */
    ZBC_WIDE
} ZbcOperand;

/* One decoded instruction. For an opcode that the table does not know, known is false, name is
 * null and length is 1 (the machine steps over such a byte). */
typedef struct ZbcInstruction {
    uint32_t pc;
    uint8_t opcode;
    uint32_t length;
    int32_t value;  /* local index, immediate, constant index or branch target */
    int32_t second; /* iinc step, dimensions */
    bool known;
    bool implemented; /* the game's interpreter has a case for it */
    ZbcOperand operand;
    const char *name;
} ZbcInstruction;

/* Decodes the instruction at pc, which must lie inside the code. An instruction that passes the
 * end of the code keeps its full length, and its operands are not read (they stay 0). */
void zbc_decode(const uint8_t *code, uint32_t code_length, uint32_t pc, ZbcInstruction *out);

/* Writes the text of a constant of the class's pool for the operand of an instruction. */
typedef void (*ZbcConstantText)(void *user, uint16_t index, char *text, size_t size);

/* The operands of an instruction as text: "12", "#7 xeno/util/Runtime.jumpEvent(I)V", "0 to 3,
 * default 40". The targets of a switch are listed on following lines when expand_tables is set.
 * constant may be null, then a constant shows as its index. Returns the length that the full
 * text has (as snprintf does). */
size_t zbc_operand_text(const ZbcInstruction *instruction, const uint8_t *code, uint32_t code_length,
                        bool expand_tables, ZbcConstantText constant, void *user, char *text, size_t size);

/* A 4-byte big-endian value, as the tables of a switch hold them. */
uint32_t zbc_read_u32(const uint8_t *p);

ZOHAR_EXTERN_C_END

#endif
