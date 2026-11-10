/* The bytecode decoder that the script reader and the debug panels share. */
#include "zohar/zbc.h"
#include "ztest.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

static void constant_name(void *, uint16_t index, char *text, size_t size) {
    snprintf(text, size, "constant%u", index);
}

static std::string text_of(const std::vector<uint8_t> &code, uint32_t pc, bool expand = false) {
    ZbcInstruction in;
    zbc_decode(code.data(), static_cast<uint32_t>(code.size()), pc, &in);
    size_t need = zbc_operand_text(&in, code.data(), static_cast<uint32_t>(code.size()), expand, constant_name, nullptr,
                                   nullptr, 0);
    std::vector<char> text(need + 1);
    zbc_operand_text(&in, code.data(), static_cast<uint32_t>(code.size()), expand, constant_name, nullptr, text.data(),
                     text.size());
    return std::string(text.data());
}

int main() {
    /* iconst_1, bipush -3, sipush 0x1234, invokestatic #157, ifeq +9, iinc 2 by -1, nop */
    std::vector<uint8_t> code = {0x04, 0x10, 0xfd, 0x11, 0x12, 0x34, 0xb8, 0x00, 0x9d,
                                 0x99, 0x00, 0x09, 0x84, 0x02, 0xff, 0x00};
    ZbcInstruction in;
    uint32_t pc = 0;
    const uint32_t lengths[] = {1, 2, 3, 3, 3, 3, 1};
    const char *const names[] = {"iconst_1", "bipush", "sipush", "invokestatic", "ifeq", "iinc", "nop"};
    for (int i = 0; i < 7; i++) {
        zbc_decode(code.data(), static_cast<uint32_t>(code.size()), pc, &in);
        ZTEST_CHECK(in.known);
        ZTEST_CHECK_STR(in.name, names[i]);
        ZTEST_CHECK_EQ(in.length, lengths[i]);
        ZTEST_CHECK_EQ(in.pc, pc);
        pc += in.length;
    }
    ZTEST_CHECK_EQ(pc, code.size());
    ZTEST_CHECK_STR(text_of(code, 1).c_str(), "-3");
    ZTEST_CHECK_STR(text_of(code, 3).c_str(), "4660");
    ZTEST_CHECK_STR(text_of(code, 6).c_str(), "#157 constant157");
    ZTEST_CHECK_STR(text_of(code, 9).c_str(), "18"); /* a branch shows its target */
    ZTEST_CHECK_STR(text_of(code, 12).c_str(), "2, -1");
    ZTEST_CHECK_STR(text_of(code, 0).c_str(), "");

    /* An opcode that does not exist is one byte that the machine steps over. */
    std::vector<uint8_t> unknown = {0xba};
    zbc_decode(unknown.data(), 1, 0, &in);
    ZTEST_CHECK(!in.known && in.name == nullptr);
    ZTEST_CHECK_EQ(in.length, 1);

    /* An instruction cut by the end of the code. */
    std::vector<uint8_t> cut = {0x11, 0x12};
    zbc_decode(cut.data(), 2, 0, &in);
    ZTEST_CHECK_EQ(in.length, 3);
    ZTEST_CHECK_EQ(in.value, 0);

    /* tableswitch at pc 0: padding to 4, default 20, low 1, high 2, two targets. */
    std::vector<uint8_t> table = {0xaa, 0, 0, 0, 0, 0, 0, 20, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 24, 0, 0, 0, 28};
    zbc_decode(table.data(), static_cast<uint32_t>(table.size()), 0, &in);
    ZTEST_CHECK_EQ(in.length, table.size());
    ZTEST_CHECK_STR(text_of(table, 0).c_str(), "1 to 2, default 20");
    std::string expanded = text_of(table, 0, true);
    ZTEST_CHECK(expanded.find("1: 24") != std::string::npos);
    ZTEST_CHECK(expanded.find("2: 28") != std::string::npos);

    /* A text buffer that is too small is cut, and the length is the full one. */
    char small[4];
    zbc_decode(code.data(), static_cast<uint32_t>(code.size()), 6, &in);
    size_t full = zbc_operand_text(&in, code.data(), static_cast<uint32_t>(code.size()), false, constant_name, nullptr,
                                   small, sizeof(small));
    ZTEST_CHECK_EQ(full, strlen("#157 constant157"));
    ZTEST_CHECK_STR(small, "#15");

    ZTEST_END();
}
