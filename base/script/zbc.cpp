#include "zohar/zbc.h"

#include <cinttypes>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace {

struct Entry {
    const char *name;
    ZbcOperand operand;
    bool implemented;
};

struct Table {
    Entry entries[256] = {};
    Table() {
        struct Row {
            int opcode;
            const char *name;
            ZbcOperand operand;
            bool implemented;
        };
        static const Row rows[] = {
            {0x00, "nop", ZBC_NONE, true},
            {0x01, "aconst_null", ZBC_NONE, true},
            {0x02, "iconst_m1", ZBC_NONE, true},
            {0x03, "iconst_0", ZBC_NONE, true},
            {0x04, "iconst_1", ZBC_NONE, true},
            {0x05, "iconst_2", ZBC_NONE, true},
            {0x06, "iconst_3", ZBC_NONE, true},
            {0x07, "iconst_4", ZBC_NONE, true},
            {0x08, "iconst_5", ZBC_NONE, true},
            {0x09, "lconst_0", ZBC_NONE, false},
            {0x0a, "lconst_1", ZBC_NONE, false},
            {0x0b, "fconst_0", ZBC_NONE, true},
            {0x0c, "fconst_1", ZBC_NONE, true},
            {0x0d, "fconst_2", ZBC_NONE, true},
            {0x0e, "dconst_0", ZBC_NONE, false},
            {0x0f, "dconst_1", ZBC_NONE, false},
            {0x10, "bipush", ZBC_BYTE, true},
            {0x11, "sipush", ZBC_SHORT, true},
            {0x12, "ldc", ZBC_CONST1, true},
            {0x13, "ldc_w", ZBC_CONST2, true},
            {0x14, "ldc2_w", ZBC_CONST2, false},
            {0x15, "iload", ZBC_LOCAL, true},
            {0x16, "lload", ZBC_LOCAL, false},
            {0x17, "fload", ZBC_LOCAL, true},
            {0x18, "dload", ZBC_LOCAL, false},
            {0x19, "aload", ZBC_LOCAL, true},
            {0x1a, "iload_0", ZBC_NONE, true},
            {0x1b, "iload_1", ZBC_NONE, true},
            {0x1c, "iload_2", ZBC_NONE, true},
            {0x1d, "iload_3", ZBC_NONE, true},
            {0x1e, "lload_0", ZBC_NONE, false},
            {0x1f, "lload_1", ZBC_NONE, false},
            {0x20, "lload_2", ZBC_NONE, false},
            {0x21, "lload_3", ZBC_NONE, false},
            {0x22, "fload_0", ZBC_NONE, true},
            {0x23, "fload_1", ZBC_NONE, true},
            {0x24, "fload_2", ZBC_NONE, true},
            {0x25, "fload_3", ZBC_NONE, true},
            {0x26, "dload_0", ZBC_NONE, false},
            {0x27, "dload_1", ZBC_NONE, false},
            {0x28, "dload_2", ZBC_NONE, false},
            {0x29, "dload_3", ZBC_NONE, false},
            {0x2a, "aload_0", ZBC_NONE, true},
            {0x2b, "aload_1", ZBC_NONE, true},
            {0x2c, "aload_2", ZBC_NONE, true},
            {0x2d, "aload_3", ZBC_NONE, true},
            {0x2e, "iaload", ZBC_NONE, true},
            {0x2f, "laload", ZBC_NONE, false},
            {0x30, "faload", ZBC_NONE, true},
            {0x31, "daload", ZBC_NONE, false},
            {0x32, "aaload", ZBC_NONE, true},
            {0x33, "baload", ZBC_NONE, true},
            {0x34, "caload", ZBC_NONE, true},
            {0x35, "saload", ZBC_NONE, true},
            {0x36, "istore", ZBC_LOCAL, true},
            {0x37, "lstore", ZBC_LOCAL, false},
            {0x38, "fstore", ZBC_LOCAL, true},
            {0x39, "dstore", ZBC_LOCAL, false},
            {0x3a, "astore", ZBC_LOCAL, true},
            {0x3b, "istore_0", ZBC_NONE, true},
            {0x3c, "istore_1", ZBC_NONE, true},
            {0x3d, "istore_2", ZBC_NONE, true},
            {0x3e, "istore_3", ZBC_NONE, true},
            {0x3f, "lstore_0", ZBC_NONE, false},
            {0x40, "lstore_1", ZBC_NONE, false},
            {0x41, "lstore_2", ZBC_NONE, false},
            {0x42, "lstore_3", ZBC_NONE, false},
            {0x43, "fstore_0", ZBC_NONE, true},
            {0x44, "fstore_1", ZBC_NONE, true},
            {0x45, "fstore_2", ZBC_NONE, true},
            {0x46, "fstore_3", ZBC_NONE, true},
            {0x47, "dstore_0", ZBC_NONE, false},
            {0x48, "dstore_1", ZBC_NONE, false},
            {0x49, "dstore_2", ZBC_NONE, false},
            {0x4a, "dstore_3", ZBC_NONE, false},
            {0x4b, "astore_0", ZBC_NONE, true},
            {0x4c, "astore_1", ZBC_NONE, true},
            {0x4d, "astore_2", ZBC_NONE, true},
            {0x4e, "astore_3", ZBC_NONE, true},
            {0x4f, "iastore", ZBC_NONE, true},
            {0x50, "lastore", ZBC_NONE, false},
            {0x51, "fastore", ZBC_NONE, true},
            {0x52, "dastore", ZBC_NONE, false},
            {0x53, "aastore", ZBC_NONE, true},
            {0x54, "bastore", ZBC_NONE, true},
            {0x55, "castore", ZBC_NONE, true},
            {0x56, "sastore", ZBC_NONE, true},
            {0x57, "pop", ZBC_NONE, true},
            {0x58, "pop2", ZBC_NONE, true},
            {0x59, "dup", ZBC_NONE, true},
            {0x5a, "dup_x1", ZBC_NONE, true},
            {0x5b, "dup_x2", ZBC_NONE, true},
            {0x5c, "dup2", ZBC_NONE, true},
            {0x5d, "dup2_x1", ZBC_NONE, true},
            {0x5e, "dup2_x2", ZBC_NONE, true},
            {0x5f, "swap", ZBC_NONE, true},
            {0x60, "iadd", ZBC_NONE, true},
            {0x61, "ladd", ZBC_NONE, false},
            {0x62, "fadd", ZBC_NONE, true},
            {0x63, "dadd", ZBC_NONE, false},
            {0x64, "isub", ZBC_NONE, true},
            {0x65, "lsub", ZBC_NONE, false},
            {0x66, "fsub", ZBC_NONE, true},
            {0x67, "dsub", ZBC_NONE, false},
            {0x68, "imul", ZBC_NONE, true},
            {0x69, "lmul", ZBC_NONE, false},
            {0x6a, "fmul", ZBC_NONE, true},
            {0x6b, "dmul", ZBC_NONE, false},
            {0x6c, "idiv", ZBC_NONE, true},
            {0x6d, "ldiv", ZBC_NONE, false},
            {0x6e, "fdiv", ZBC_NONE, true},
            {0x6f, "ddiv", ZBC_NONE, false},
            {0x70, "irem", ZBC_NONE, true},
            {0x71, "lrem", ZBC_NONE, false},
            {0x72, "frem", ZBC_NONE, true},
            {0x73, "drem", ZBC_NONE, false},
            {0x74, "ineg", ZBC_NONE, true},
            {0x75, "lneg", ZBC_NONE, false},
            {0x76, "fneg", ZBC_NONE, true},
            {0x77, "dneg", ZBC_NONE, false},
            {0x78, "ishl", ZBC_NONE, true},
            {0x79, "lshl", ZBC_NONE, false},
            {0x7a, "ishr", ZBC_NONE, true},
            {0x7b, "lshr", ZBC_NONE, false},
            {0x7c, "iushr", ZBC_NONE, true},
            {0x7d, "lushr", ZBC_NONE, false},
            {0x7e, "iand", ZBC_NONE, true},
            {0x7f, "land", ZBC_NONE, false},
            {0x80, "ior", ZBC_NONE, true},
            {0x81, "lor", ZBC_NONE, false},
            {0x82, "ixor", ZBC_NONE, true},
            {0x83, "lxor", ZBC_NONE, false},
            {0x84, "iinc", ZBC_IINC, true},
            {0x85, "i2l", ZBC_NONE, false},
            {0x86, "i2f", ZBC_NONE, true},
            {0x87, "i2d", ZBC_NONE, false},
            {0x88, "l2i", ZBC_NONE, false},
            {0x89, "l2f", ZBC_NONE, false},
            {0x8a, "l2d", ZBC_NONE, false},
            {0x8b, "f2i", ZBC_NONE, true},
            {0x8c, "f2l", ZBC_NONE, false},
            {0x8d, "f2d", ZBC_NONE, false},
            {0x8e, "d2i", ZBC_NONE, false},
            {0x8f, "d2l", ZBC_NONE, false},
            {0x90, "d2f", ZBC_NONE, false},
            {0x91, "i2b", ZBC_NONE, false},
            {0x92, "i2c", ZBC_NONE, true},
            {0x93, "i2s", ZBC_NONE, true},
            {0x94, "lcmp", ZBC_NONE, false},
            {0x95, "fcmpl", ZBC_NONE, true},
            {0x96, "fcmpg", ZBC_NONE, true},
            {0x97, "dcmpl", ZBC_NONE, false},
            {0x98, "dcmpg", ZBC_NONE, false},
            {0x99, "ifeq", ZBC_BRANCH, true},
            {0x9a, "ifne", ZBC_BRANCH, true},
            {0x9b, "iflt", ZBC_BRANCH, true},
            {0x9c, "ifge", ZBC_BRANCH, true},
            {0x9d, "ifgt", ZBC_BRANCH, true},
            {0x9e, "ifle", ZBC_BRANCH, true},
            {0x9f, "if_icmpeq", ZBC_BRANCH, true},
            {0xa0, "if_icmpne", ZBC_BRANCH, true},
            {0xa1, "if_icmplt", ZBC_BRANCH, true},
            {0xa2, "if_icmpge", ZBC_BRANCH, true},
            {0xa3, "if_icmpgt", ZBC_BRANCH, true},
            {0xa4, "if_icmple", ZBC_BRANCH, true},
            {0xa5, "if_acmpeq", ZBC_BRANCH, true},
            {0xa6, "if_acmpne", ZBC_BRANCH, true},
            {0xa7, "goto", ZBC_BRANCH, true},
            {0xa8, "jsr", ZBC_BRANCH, true},
            {0xa9, "ret", ZBC_LOCAL, true},
            {0xaa, "tableswitch", ZBC_TABLE, true},
            {0xab, "lookupswitch", ZBC_LOOKUP, true},
            {0xac, "ireturn", ZBC_NONE, true},
            {0xad, "lreturn", ZBC_NONE, false},
            {0xae, "freturn", ZBC_NONE, true},
            {0xaf, "dreturn", ZBC_NONE, false},
            {0xb0, "areturn", ZBC_NONE, true},
            {0xb1, "return", ZBC_NONE, true},
            {0xb2, "getstatic", ZBC_CONST2, true},
            {0xb3, "putstatic", ZBC_CONST2, true},
            {0xb4, "getfield", ZBC_CONST2, true},
            {0xb5, "putfield", ZBC_CONST2, true},
            {0xb6, "invokevirtual", ZBC_CONST2, true},
            {0xb7, "invokespecial", ZBC_CONST2, true},
            {0xb8, "invokestatic", ZBC_CONST2, true},
            {0xb9, "invokeinterface", ZBC_INTERFACE, true},
            {0xbb, "new", ZBC_CONST2, true},
            {0xbc, "newarray", ZBC_ATYPE, true},
            {0xbd, "anewarray", ZBC_CONST2, true},
            {0xbe, "arraylength", ZBC_NONE, true},
            {0xbf, "athrow", ZBC_NONE, false},
            {0xc0, "checkcast", ZBC_CONST2, true},
            {0xc1, "instanceof", ZBC_CONST2, true},
            {0xc2, "monitorenter", ZBC_NONE, false},
            {0xc3, "monitorexit", ZBC_NONE, false},
            {0xc4, "wide", ZBC_WIDE, true},
            {0xc5, "multianewarray", ZBC_MULTIARRAY, false},
            {0xc6, "ifnull", ZBC_BRANCH, true},
            {0xc7, "ifnonnull", ZBC_BRANCH, true},
            {0xc8, "goto_w", ZBC_BRANCH4, true},
            {0xc9, "jsr_w", ZBC_BRANCH4, true},
        };
        for (const Row &row : rows)
            entries[row.opcode] = Entry{row.name, row.operand, row.implemented};
    }
};

/* The table is built once, by the first call on any thread (a function's static object is
 * initialised under the language's own lock), and only read after that. */
const Entry *entry_of(uint8_t opcode) {
    static const Table table;
    return table.entries[opcode].name ? &table.entries[opcode] : nullptr;
}

/* Appends formatted text at the end of the used part and advances it. */
struct Out {
    char *text;
    size_t size;
    size_t used = 0;

    void add(const char *format, ...) ZOHAR_PRINTF(2, 3) {
        char piece[1024];
        va_list arguments;
        va_start(arguments, format);
        int n = std::vsnprintf(piece, sizeof(piece), format, arguments);
        va_end(arguments);
        if (n < 0)
            return;
        if (size > 0 && used < size) {
            size_t room = size - used - 1;
            size_t copy = static_cast<size_t>(n) < room ? static_cast<size_t>(n) : room;
            std::memcpy(text + used, piece, copy);
            text[used + copy] = 0;
        }
        used += static_cast<size_t>(n);
    }
};

} // namespace

uint32_t zbc_read_u32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1]) << 16 | static_cast<uint32_t>(p[2]) << 8 |
           p[3];
}

void zbc_decode(const uint8_t *code, uint32_t code_length, uint32_t pc, ZbcInstruction *out) {
    ZbcInstruction d = {};
    d.pc = pc;
    d.opcode = code[pc];
    d.length = 1;
    d.operand = ZBC_NONE;
    const Entry *in = entry_of(d.opcode);
    auto left = [&](uint32_t count) { return pc + count <= code_length; };
    if (!in) {
        *out = d;
        return;
    }
    d.known = true;
    d.name = in->name;
    d.operand = in->operand;
    d.implemented = in->implemented;
    switch (in->operand) {
    case ZBC_NONE: break;
    case ZBC_LOCAL:
    case ZBC_CONST1:
    case ZBC_ATYPE:
        d.length = 2;
        if (left(2))
            d.value = code[pc + 1];
        break;
    case ZBC_BYTE:
        d.length = 2;
        if (left(2))
            d.value = static_cast<int8_t>(code[pc + 1]);
        break;
    case ZBC_SHORT:
        d.length = 3;
        if (left(3))
            d.value = static_cast<int16_t>(code[pc + 1] << 8 | code[pc + 2]);
        break;
    case ZBC_CONST2:
        d.length = 3;
        if (left(3))
            d.value = code[pc + 1] << 8 | code[pc + 2];
        break;
    case ZBC_BRANCH:
        d.length = 3;
        if (left(3))
            d.value = static_cast<int32_t>(pc) + static_cast<int16_t>(code[pc + 1] << 8 | code[pc + 2]);
        break;
    case ZBC_BRANCH4:
        d.length = 5;
        if (left(5))
            d.value = static_cast<int32_t>(pc + zbc_read_u32(code + pc + 1));
        break;
    case ZBC_IINC:
        d.length = 3;
        if (left(3)) {
            d.value = code[pc + 1];
            d.second = static_cast<int8_t>(code[pc + 2]);
        }
        break;
    case ZBC_INTERFACE:
        d.length = 5;
        if (left(5))
            d.value = code[pc + 1] << 8 | code[pc + 2];
        break;
    case ZBC_MULTIARRAY:
        d.length = 4;
        if (left(4)) {
            d.value = code[pc + 1] << 8 | code[pc + 2];
            d.second = code[pc + 3];
        }
        break;
    case ZBC_WIDE: d.length = left(2) && code[pc + 1] == 0x84 ? 6 : 4; break;
    case ZBC_TABLE: {
        uint32_t base = (pc + 4) & ~3u;
        d.length = base - pc + 12;
        if (base + 12 <= code_length) {
            int32_t low = static_cast<int32_t>(zbc_read_u32(code + base + 4));
            int32_t high = static_cast<int32_t>(zbc_read_u32(code + base + 8));
            /* A method's code is shorter than 65536 bytes, so a switch with more entries is
             * damaged data: its length stops after the header and its entries are not read. */
            if (high >= low && static_cast<uint64_t>(high) - static_cast<uint64_t>(low) < 65536)
                d.length += static_cast<uint32_t>(high - low + 1) * 4;
        }
        break;
    }
    case ZBC_LOOKUP: {
        uint32_t base = (pc + 4) & ~3u;
        d.length = base - pc + 8;
        if (base + 8 <= code_length) {
            uint32_t pairs = zbc_read_u32(code + base + 4);
            if (pairs < 65536) /* the same limit as a tableswitch */
                d.length += pairs * 8;
        }
        break;
    }
    }
    *out = d;
}

size_t zbc_operand_text(const ZbcInstruction *in, const uint8_t *code, uint32_t length, bool expand_tables,
                        ZbcConstantText constant, void *user, char *text, size_t size) {
    Out out = {text, size};
    if (size > 0)
        text[0] = 0;
    const uint32_t pc = in->pc;
    switch (in->operand) {
    case ZBC_NONE: break;
    case ZBC_LOCAL:
    case ZBC_BYTE:
    case ZBC_SHORT: out.add("%d", in->value); break;
    case ZBC_CONST1:
    case ZBC_CONST2:
    case ZBC_INTERFACE:
    case ZBC_MULTIARRAY: {
        uint16_t index = static_cast<uint16_t>(in->value);
        out.add("#%u ", index);
        if (constant) {
            char piece[1024];
            piece[0] = 0;
            constant(user, index, piece, sizeof(piece));
            out.add("%s", piece);
        }
        break;
    }
    case ZBC_BRANCH:
    case ZBC_BRANCH4: out.add("%d", in->value); break;
    case ZBC_IINC: out.add("%d, %d", in->value, in->second); break;
    case ZBC_ATYPE: {
        static const char *const names[] = {"boolean", "char", "float", "double", "byte", "short", "int", "long"};
        if (in->value >= 4 && in->value <= 11)
            out.add("%s", names[in->value - 4]);
        else
            out.add("%d", in->value);
        break;
    }
    case ZBC_WIDE: out.add("; the machine does not widen, see the machine's documentation"); break;
    case ZBC_TABLE: {
        uint32_t base = (pc + 4) & ~3u;
        if (base + 12 <= length) {
            int32_t low = static_cast<int32_t>(zbc_read_u32(code + base + 4));
            int32_t high = static_cast<int32_t>(zbc_read_u32(code + base + 8));
            out.add("%d to %d, default %d", low, high, static_cast<int32_t>(pc + zbc_read_u32(code + base)));
            for (int64_t k = low; expand_tables && k <= high && base + 12 + (k - low) * 4 + 4 <= length; k++)
                out.add("\n           %16s%" PRId64 ": %d", "", k,
                        static_cast<int32_t>(pc + zbc_read_u32(code + base + 12 + (k - low) * 4)));
        }
        break;
    }
    case ZBC_LOOKUP: {
        uint32_t base = (pc + 4) & ~3u;
        if (base + 8 <= length) {
            uint32_t pairs = zbc_read_u32(code + base + 4);
            out.add("%u pairs, default %d", pairs, static_cast<int32_t>(pc + zbc_read_u32(code + base)));
            for (uint32_t k = 0; expand_tables && k < pairs && base + 8 + k * 8 + 8 <= length; k++)
                out.add("\n           %16s%d: %d", "", static_cast<int32_t>(zbc_read_u32(code + base + 8 + k * 8)),
                        static_cast<int32_t>(pc + zbc_read_u32(code + base + 12 + k * 8)));
        }
        break;
    }
    }
    return out.used;
}
