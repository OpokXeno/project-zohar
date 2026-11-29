/* Episode I's text for mods: see x1_text_forms.h. */
#include "x1_text_forms.h"

#include "x1_script_volume.h"

#include "engine/zgc_game_text.h"
#include "engine/zgc_text_table.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x1 {

namespace {

/* ---- The font ---- */

/* The operand bytes of the font's control codes (xglFontGetSPcodeSize). */
const uint8_t kControlSizes[32] = {0, 1, 1, 1, 1, 1,   3, 0, 255, 0, 0, 0, 3, 1, 5, 3,
                                   5, 6, 2, 2, 0, 255, 0, 7, 1,   1, 0, 1, 0, 0, 0, 0};
const uint8_t kPositionSizes[8] = {2, 2, 3, 2, 2, 0, 0, 0};

/* The font draws the rows 0xa1 to 0xcf of JIS X 0208; the codes from 0xd0 on are the cells of its
 * proportional block, which the glyph escapes name. */
bool draws(uint8_t high, uint8_t low) {
    return high >= 0xA1 && high <= 0xCF && low >= 0xA1 && low <= 0xFE;
}

/* The characters of the glyph escapes #00 to #3f and #86 by the glyphs of the game's fonts: the
 * accented Latin letters, the ligatures fi and fl and the long dash. The other escapes are written
 * as tags. */
const uint32_t kEscapeChars[256] = {0x00C6,
                                    0x00C0,
                                    0x00C2,
                                    0x00C4,
                                    0x00C1,
                                    0x00C5,
                                    0x00C3,
                                    0x00C7,
                                    0x00C9,
                                    0x00CA,
                                    0x00CB,
                                    0x00C8,
                                    0x00CD,
                                    0x00CE,
                                    0x00CF,
                                    0x00CC,
                                    0x00D0,
                                    0x00D1,
                                    0x0152,
                                    0x00D3,
                                    0x00D4,
                                    0x00D6,
                                    0x00D2,
                                    0x00D5,
                                    0x00D8,
                                    0x00DA,
                                    0x00DB,
                                    0x00DC,
                                    0x00D9,
                                    0x00DD,
                                    0x0178,
                                    0,
                                    0x00E6,
                                    0x00E0,
                                    0x00E2,
                                    0x00E4,
                                    0x00E1,
                                    0x00E5,
                                    0x00E3,
                                    0x00E7,
                                    0x00E9,
                                    0x00EA,
                                    0x00EB,
                                    0x00E8,
                                    0xFB01,
                                    0xFB02,
                                    0x00ED,
                                    0x00EE,
                                    0x00EF,
                                    0x00EC,
                                    0x00F1,
                                    0x0153,
                                    0x00F3,
                                    0x00F4,
                                    0x00F6,
                                    0x00F2,
                                    0x00F5,
                                    0x00F8,
                                    0x00FA,
                                    0x00FB,
                                    0x00FC,
                                    0x00F9,
                                    0x00FD,
                                    0x00FF,
                                    /* 0x40 */ 0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    /* 0x50 */ 0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    /* 0x60 */ 0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    /* 0x70 */ 0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    /* 0x80 */ 0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0x2014,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0,
                                    0};

const zgc::GameTextFont &font() {
    static const zgc::GameTextFont f = [] {
        zgc::GameTextFont made;
        made.control_sizes = kControlSizes;
        made.position_sizes = kPositionSizes;
        made.draws = draws;
        made.escape_chars = kEscapeChars;
        return made;
    }();
    return f;
}

void copy_error(char *out, size_t size, const std::string &text) {
    if (out && size)
        std::snprintf(out, size, "%s", text.c_str());
}

std::string lower_text(std::string text) {
    for (char &c : text)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return text;
}

bool read_file(ZfsSystem *files, const std::string &path, std::vector<uint8_t> &out) {
    ZfsFile *f = zfs_open(files, path.c_str());
    if (!f)
        return false;
    out.resize(static_cast<size_t>(zfs_size(f)));
    const bool ok = out.empty() || zfs_read(f, 0, out.data(), static_cast<int64_t>(out.size())) == Z_OK;
    zfs_close(f);
    return ok;
}

/* ---- Which string constants the scripts show ----
 *
 * A graph of where references flow: nodes are string constants, the locals (and so the parameters)
 * and the results of methods, fields, arrays and their elements, StringBuffers and their contents,
 * and the arguments and results of call sites by the method they name. A call site is joined to the
 * methods it may reach once every class is known (the library's and the volume's), and the text
 * arguments of the natives that draw text lead to the node "shown". A constant is shown when a path
 * leads from it to that node. */

enum : uint16_t { ACC_STATIC = 0x0008, ACC_NATIVE = 0x0100 };

struct Graph {
    std::unordered_map<std::string, int> ids;
    std::vector<std::string> names;
    std::vector<std::pair<int, int>> edges;

    int node(const std::string &name) {
        auto at = ids.find(name);
        if (at != ids.end())
            return at->second;
        const int id = static_cast<int>(names.size());
        ids.emplace(name, id);
        names.push_back(name);
        return id;
    }
    int elem(int id) {
        const std::string &name = names[static_cast<size_t>(id)];
        return name.rfind("E|", 0) == 0 ? id : node("E|" + name);
    }
    /* A reference flows from a to b: an array's elements flow both ways with it. */
    void flow(int a, int b) {
        edges.push_back({a, b});
        const bool a_elem = names[static_cast<size_t>(a)].rfind("E|", 0) == 0;
        const bool b_elem = names[static_cast<size_t>(b)].rfind("E|", 0) == 0;
        if (!a_elem && !b_elem && names[static_cast<size_t>(b)] != "SHOWN") {
            const int ea = elem(a), eb = elem(b);
            edges.push_back({ea, eb});
            edges.push_back({eb, ea});
        }
    }
};

using Set = std::vector<int>;

void add_to(Set &set, int id) {
    auto at = std::lower_bound(set.begin(), set.end(), id);
    if (at == set.end() || *at != id)
        set.insert(at, id);
}

Set joined(const Set &a, const Set &b) {
    Set out;
    std::set_union(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(out));
    return out;
}

/* The parameter slots of a descriptor: for each, whether it holds a reference and its size. */
struct Signature {
    std::vector<std::pair<bool, int>> args; /* reference, slots */
    bool returns_reference = false;
    int return_slots = 0;
};

Signature parse_descriptor(const std::string &d) {
    Signature s;
    size_t i = 1;
    auto one = [&](size_t &at, bool &reference, int &slots) {
        reference = false;
        slots = 1;
        if (at >= d.size())
            return;
        const char c = d[at];
        if (c == '[') {
            while (at < d.size() && d[at] == '[')
                at++;
            if (at < d.size() && d[at] == 'L')
                at = d.find(';', at);
            at++;
            reference = true;
            return;
        }
        if (c == 'L') {
            at = d.find(';', at) + 1;
            reference = true;
            return;
        }
        slots = c == 'J' || c == 'D' ? 2 : c == 'V' ? 0 : 1;
        at++;
    };
    while (i < d.size() && d[i] != ')') {
        bool reference;
        int slots;
        one(i, reference, slots);
        s.args.push_back({reference, slots});
    }
    if (i < d.size()) {
        i++;
        bool reference;
        int slots;
        one(i, reference, slots);
        s.returns_reference = reference;
        s.return_slots = slots;
    }
    return s;
}

int s16(const uint8_t *p) {
    return static_cast<int16_t>(p[0] << 8 | p[1]);
}
int s32(const uint8_t *p) {
    return static_cast<int32_t>(static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1]) << 16 |
                                static_cast<uint32_t>(p[2]) << 8 | p[3]);
}
uint16_t u16(const uint8_t *p) {
    return static_cast<uint16_t>(p[0] << 8 | p[1]);
}

/* The length of the instruction at pc, 0 for one the machine does not take. */
size_t instruction_length(const uint8_t *code, size_t length, size_t pc) {
    static const uint8_t kLength[256] = {/* 0x00 */ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
                                         /* 0x10 */ 2, 3, 2, 3, 3, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1,
                                         /* 0x20 */ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
                                         /* 0x30 */ 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1,
                                         /* 0x40 */ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
                                         /* 0x50 */ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
                                         /* 0x60 */ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
                                         /* 0x70 */ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
                                         /* 0x80 */ 1, 1, 1, 1, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
                                         /* 0x90 */ 1, 1, 1, 1, 1, 1, 1, 1, 1, 3, 3, 3, 3, 3, 3, 3,
                                         /* 0xa0 */ 3, 3, 3, 3, 3, 3, 3, 3, 3, 2, 0, 0, 1, 1, 1, 1,
                                         /* 0xb0 */ 1, 1, 3, 3, 3, 3, 3, 3, 3, 5, 0, 3, 2, 3, 1, 1,
                                         /* 0xc0 */ 3, 3, 1, 1, 0, 4, 3, 3, 5, 5, 0, 0, 0, 0, 0, 0};
    const uint8_t op = code[pc];
    if (op == 0xAA || op == 0xAB) {
        size_t at = (pc + 4) & ~static_cast<size_t>(3);
        if (at + 12 > length)
            return 0;
        if (op == 0xAA) {
            const int low = s32(code + at + 4), high = s32(code + at + 8);
            if (high < low)
                return 0;
            return at + 12 + static_cast<size_t>(high - low + 1) * 4 - pc;
        }
        const int pairs = s32(code + at + 4);
        if (pairs < 0)
            return 0;
        return at + 8 + static_cast<size_t>(pairs) * 8 - pc;
    }
    return kLength[op];
}

/* The edges of one method. this_class names the constants; key is "Class.name(descriptor)". */
void method_edges(Graph &graph, const script::ClassFile &cls, const script::Member &method, const std::string &key) {
    if (!method.has_code || method.code_length == 0 || method.code_at + method.code_length > cls.size)
        return;
    const uint8_t *code = cls.bytes + method.code_at;
    const size_t length = method.code_length;
    const std::string class_name = cls.name();
    auto local = [&](int slot) { return graph.node("L|" + key + "|" + std::to_string(slot)); };
    const int ret = graph.node("R|" + key);
    std::map<size_t, std::vector<Set>> in;
    std::vector<size_t> work;
    in[0] = {};
    work.push_back(0);
    auto merge = [&](size_t pc, const std::vector<Set> &stack) {
        auto at = in.find(pc);
        if (at == in.end()) {
            in[pc] = stack;
            work.push_back(pc);
            return;
        }
        if (at->second.size() != stack.size())
            return;
        bool changed = false;
        for (size_t i = 0; i < stack.size(); i++) {
            Set u = joined(at->second[i], stack[i]);
            if (u.size() != at->second[i].size()) {
                at->second[i] = std::move(u);
                changed = true;
            }
        }
        if (changed)
            work.push_back(pc);
    };
    int guard = 0;
    while (!work.empty() && guard++ < 200000) {
        const size_t pc = work.back();
        work.pop_back();
        if (pc >= length)
            continue;
        std::vector<Set> stack = in[pc];
        const uint8_t op = code[pc];
        const size_t n = instruction_length(code, length, pc);
        if (n == 0 || pc + n > length)
            continue;
        auto pop = [&]() {
            Set s;
            if (!stack.empty()) {
                s = std::move(stack.back());
                stack.pop_back();
            }
            return s;
        };
        auto pops = [&](int count) {
            for (int i = 0; i < count; i++)
                pop();
        };
        auto push_empty = [&](int count) {
            for (int i = 0; i < count; i++)
                stack.emplace_back();
        };
        auto flow_set = [&](const Set &from, int to) {
            for (int id : from)
                graph.flow(id, to);
        };
        std::vector<size_t> next = {pc + n};
        if (op <= 0x0F) {
            push_empty(op == 0x09 || op == 0x0A || op == 0x0E || op == 0x0F ? 2 : 1);
        } else if (op == 0x10 || op == 0x11) {
            push_empty(1);
        } else if (op == 0x12 || op == 0x13 || op == 0x14) {
            const uint16_t index = op == 0x12 ? code[pc + 1] : u16(code + pc + 1);
            if (op == 0x14) {
                push_empty(2);
            } else if (index < cls.constants.size() && cls.constants[index].tag == script::TAG_STRING) {
                stack.push_back({graph.node("C|" + class_name + "|" + std::to_string(index))});
            } else {
                push_empty(1);
            }
        } else if (op >= 0x15 && op <= 0x2D) {
            int slot = -1, size = 1;
            bool reference = false;
            if (op <= 0x19) {
                slot = code[pc + 1];
                size = op == 0x16 || op == 0x18 ? 2 : 1;
                reference = op == 0x19;
            } else {
                const int kind = (op - 0x1A) / 4;
                slot = (op - 0x1A) % 4;
                size = kind == 1 || kind == 3 ? 2 : 1;
                reference = kind == 4;
            }
            if (reference)
                stack.push_back({local(slot)});
            else
                push_empty(size);
        } else if (op >= 0x2E && op <= 0x35) {
            const Set index = pop();
            (void)index;
            const Set array = pop();
            if (op == 0x32) {
                Set out;
                for (int id : array)
                    add_to(out, graph.elem(id));
                stack.push_back(out);
            } else {
                push_empty(op == 0x2F || op == 0x31 ? 2 : 1);
            }
        } else if (op >= 0x36 && op <= 0x4E) {
            int slot = -1, size = 1;
            bool reference = false;
            if (op <= 0x3A) {
                slot = code[pc + 1];
                size = op == 0x37 || op == 0x39 ? 2 : 1;
                reference = op == 0x3A;
            } else {
                const int kind = (op - 0x3B) / 4;
                slot = (op - 0x3B) % 4;
                size = kind == 1 || kind == 3 ? 2 : 1;
                reference = kind == 4;
            }
            if (reference)
                flow_set(pop(), local(slot));
            else
                pops(size);
        } else if (op >= 0x4F && op <= 0x56) {
            if (op == 0x53) {
                const Set value = pop();
                pop();
                const Set array = pop();
                for (int a : array)
                    flow_set(value, graph.elem(a));
            } else {
                pops(op == 0x50 || op == 0x52 ? 4 : 3);
            }
        } else if (op == 0x57) {
            pops(1);
        } else if (op == 0x58) {
            pops(2);
        } else if (op >= 0x59 && op <= 0x5F) {
            if (stack.size() < 4)
                stack.insert(stack.begin(), 4 - stack.size(), Set());
            const size_t top = stack.size();
            Set v1 = stack[top - 1], v2 = stack[top - 2], v3 = stack[top - 3];
            switch (op) {
            case 0x59: stack.push_back(v1); break;
            case 0x5A:
                stack.resize(top - 2);
                stack.insert(stack.end(), {v1, v2, v1});
                break;
            case 0x5B:
                stack.resize(top - 3);
                stack.insert(stack.end(), {v1, v3, v2, v1});
                break;
            case 0x5C: stack.insert(stack.end(), {v2, v1}); break;
            case 0x5D:
                stack.resize(top - 3);
                stack.insert(stack.end(), {v2, v1, v3, v2, v1});
                break;
            case 0x5E: {
                Set v4 = stack[top - 4];
                stack.resize(top - 4);
                stack.insert(stack.end(), {v2, v1, v4, v3, v2, v1});
                break;
            }
            case 0x5F:
                stack[top - 1] = v2;
                stack[top - 2] = v1;
                break;
            }
        } else if (op >= 0x60 && op <= 0x98) {
            static const uint8_t kPop[] = {/* 0x60 */ 2, 4, 2, 4, 2, 4, 2, 4, 2, 4, 2, 4, 2, 4, 2, 4,
                                           /* 0x70 */ 2, 4, 2, 4, 1, 2, 1, 2, 2, 3, 2, 3, 2, 3, 2, 4,
                                           /* 0x80 */ 2, 4, 2, 4, 0, 1, 1, 1, 2, 2, 2, 1, 1, 1, 2, 2,
                                           /* 0x90 */ 2, 1, 1, 1, 4, 2, 2, 4, 4};
            static const uint8_t kPush[] = {/* 0x60 */ 1, 2, 1, 2, 1, 2, 1, 2, 1, 2, 1, 2, 1, 2, 1, 2,
                                            /* 0x70 */ 1, 2, 1, 2, 1, 2, 1, 2, 1, 2, 1, 2, 1, 2, 1, 2,
                                            /* 0x80 */ 1, 2, 1, 2, 0, 2, 1, 2, 1, 1, 2, 1, 2, 2, 1, 2,
                                            /* 0x90 */ 1, 1, 1, 1, 1, 1, 1, 1, 1};
            pops(kPop[op - 0x60]);
            push_empty(kPush[op - 0x60]);
        } else if ((op >= 0x99 && op <= 0xA7) || op == 0xC6 || op == 0xC7 || op == 0xC8) {
            const int target = op == 0xC8 ? s32(code + pc + 1) : s16(code + pc + 1);
            if (op != 0xA7 && op != 0xC8)
                pops(op >= 0x9F && op <= 0xA6 ? 2 : 1);
            const size_t to = static_cast<size_t>(static_cast<int64_t>(pc) + target);
            if (op == 0xA7 || op == 0xC8)
                next = {to};
            else
                next.push_back(to);
        } else if (op == 0xAA || op == 0xAB) {
            pops(1);
            size_t at = (pc + 4) & ~static_cast<size_t>(3);
            next = {static_cast<size_t>(static_cast<int64_t>(pc) + s32(code + at))};
            if (op == 0xAA) {
                const int low = s32(code + at + 4), high = s32(code + at + 8);
                for (int k = 0; k <= high - low; k++)
                    next.push_back(static_cast<size_t>(static_cast<int64_t>(pc) + s32(code + at + 12 + 4 * k)));
            } else {
                const int pairs = s32(code + at + 4);
                for (int k = 0; k < pairs; k++)
                    next.push_back(static_cast<size_t>(static_cast<int64_t>(pc) + s32(code + at + 12 + 8 * k)));
            }
        } else if (op >= 0xAC && op <= 0xB1) {
            if (op == 0xB0)
                flow_set(pop(), ret);
            next.clear();
        } else if (op >= 0xB2 && op <= 0xB5) {
            std::string owner, name, descriptor;
            if (!cls.member_ref(u16(code + pc + 1), owner, name, descriptor))
                continue;
            const bool reference = !descriptor.empty() && (descriptor[0] == 'L' || descriptor[0] == '[');
            const int size = descriptor == "J" || descriptor == "D" ? 2 : 1;
            const int field = graph.node("F|" + owner + "." + name);
            if (op == 0xB2 || op == 0xB4) {
                if (op == 0xB4)
                    pops(1);
                if (reference)
                    stack.push_back({field});
                else
                    push_empty(size);
            } else {
                if (reference)
                    flow_set(pop(), field);
                else
                    pops(size);
                if (op == 0xB5)
                    pops(1);
            }
        } else if (op >= 0xB6 && op <= 0xB9) {
            std::string owner, name, descriptor;
            if (!cls.member_ref(u16(code + pc + 1), owner, name, descriptor))
                continue;
            const Signature sig = parse_descriptor(descriptor);
            const bool is_static = op == 0xB8;
            std::vector<Set> args(sig.args.size());
            for (size_t k = sig.args.size(); k-- > 0;) {
                if (sig.args[k].second == 2)
                    pops(1);
                args[k] = pop();
            }
            Set receiver;
            if (!is_static)
                receiver = pop();
            const std::string call = owner + "." + name + descriptor;
            if (owner == "java/lang/StringBuffer") {
                /* The texts a StringBuffer joins are its content, which toString gives. */
                Set content;
                for (int r : receiver)
                    if (graph.names[static_cast<size_t>(r)].rfind("S|", 0) == 0)
                        add_to(content, graph.node("T|" + graph.names[static_cast<size_t>(r)]));
                if ((name == "append" || name == "<init>") && !args.empty() && sig.args[0].first)
                    for (int c : content)
                        flow_set(args[0], c);
                if (sig.returns_reference)
                    stack.push_back(name == "toString" ? content : receiver);
                else
                    push_empty(sig.return_slots);
            } else if (owner == "java/lang/String") {
                Set all = receiver;
                for (size_t k = 0; k < args.size(); k++)
                    if (sig.args[k].first)
                        all = joined(all, args[k]);
                const std::string string_result = ")Ljava/lang/String;";
                if (descriptor.size() > string_result.size() &&
                    descriptor.compare(descriptor.size() - string_result.size(), string_result.size(), string_result) ==
                        0)
                    stack.push_back(all);
                else if (sig.returns_reference)
                    push_empty(1);
                else
                    push_empty(sig.return_slots);
            } else {
                int slot = 0;
                if (!is_static)
                    flow_set(receiver, graph.node("A|" + call + "|" + std::to_string(slot++)));
                for (size_t k = 0; k < args.size(); k++) {
                    if (sig.args[k].first)
                        flow_set(args[k], graph.node("A|" + call + "|" + std::to_string(slot)));
                    slot += sig.args[k].second;
                }
                if (sig.returns_reference)
                    stack.push_back({graph.node("Q|" + call)});
                else
                    push_empty(sig.return_slots);
            }
        } else if (op == 0xBB) {
            const std::string owner = cls.class_name(u16(code + pc + 1));
            if (owner == "java/lang/StringBuffer")
                stack.push_back({graph.node("S|" + key + "|" + std::to_string(pc))});
            else
                push_empty(1);
        } else if (op == 0xBC) {
            pops(1);
            push_empty(1);
        } else if (op == 0xBD) {
            pops(1);
            stack.push_back({graph.node("N|" + key + "|" + std::to_string(pc))});
        } else if (op == 0xBE || op == 0xC1) {
            pops(1);
            push_empty(1);
        } else if (op == 0xBF) {
            next.clear();
        } else if (op == 0xC0) {
            /* checkcast keeps the value */
        } else if (op == 0xC2 || op == 0xC3) {
            pops(1);
        } else if (op == 0xC5) {
            pops(code[pc + 3]);
            stack.push_back({graph.node("N|" + key + "|" + std::to_string(pc))});
        } else if (op == 0x84 || op == 0x00) {
        } else {
            continue; /* jsr, ret, wide: not in the game's classes */
        }
        for (size_t to : next)
            merge(to, stack);
    }
}

/* The natives whose argument a text is drawn from: the slot (0 the window or menu itself), and
 * whether the argument is an array of texts. */
struct Sink {
    const char *method;
    int slot;
    bool array;
};
const Sink kSinks[] = {
    {"xeno/util/Window.print(Ljava/lang/String;)V", 1, false},
    {"xeno/util/Window.print([Ljava/lang/String;I)V", 1, true},
    {"xeno/util/Menu.addQuery(Ljava/lang/String;)V", 1, false},
    {"xeno/util/Menu.addQuery([Ljava/lang/String;I)V", 1, true},
    {"xeno/util/Menu.addItem(Ljava/lang/String;)V", 1, false},
};

/* The classes the machine finds, by name: the library's first, a volume's class of the same name
 * after them, as the class database looks them up by slot. */
struct Classes {
    std::map<std::string, const script::ClassFile *> by_name;
    std::map<std::string, std::vector<std::string>> subclasses;
    void add(const script::ClassFile &cls) {
        if (cls.stub())
            return;
        const std::string name = cls.name();
        if (by_name.count(name))
            return;
        by_name[name] = &cls;
        subclasses[cls.super()].push_back(name);
    }
    const script::Member *declared(const std::string &cls, const std::string &name,
                                   const std::string &descriptor) const {
        auto at = by_name.find(cls);
        if (at == by_name.end())
            return nullptr;
        for (const script::Member &m : at->second->methods)
            if (m.name == name && m.descriptor == descriptor)
                return &m;
        return nullptr;
    }
    /* The methods a call of owner.name may run: the one found from owner up, and those of the
     * classes below owner. */
    std::vector<std::pair<std::string, const script::Member *>>
    targets(const std::string &owner, const std::string &name, const std::string &descriptor) const {
        std::vector<std::pair<std::string, const script::Member *>> out;
        for (std::string c = owner; !c.empty();) {
            if (const script::Member *m = declared(c, name, descriptor)) {
                out.push_back({c, m});
                break;
            }
            auto at = by_name.find(c);
            c = at == by_name.end() ? std::string() : at->second->super();
        }
        std::vector<std::string> below = {owner};
        for (size_t i = 0; i < below.size(); i++) {
            auto at = subclasses.find(below[i]);
            if (at == subclasses.end())
                continue;
            for (const std::string &sub : at->second) {
                below.push_back(sub);
                if (const script::Member *m = declared(sub, name, descriptor))
                    out.push_back({sub, m});
            }
        }
        return out;
    }
};

/* The library volumes, read once: their classes and the edges of their methods. */
struct Library {
    std::vector<std::unique_ptr<script::LoadedVolume>> volumes;
    Graph graph;
    bool ok = false;
    std::string error;
};

const char *const kLibraryVolumes[] = {"data\\system.evt", "data\\base.evt"};

bool load_volume(ZfsSystem *files, const std::string &path, script::LoadedVolume &v, std::string &error) {
    if (!read_file(files, path, v.volume.data)) {
        error = "the game has no file " + path;
        return false;
    }
    std::string why;
    if (!script::parse_loaded_volume(v, why)) {
        error = path + " is not a script volume: " + why;
        return false;
    }
    return true;
}

void class_edges(Graph &graph, const script::ClassFile &cls) {
    if (cls.stub())
        return;
    const std::string name = cls.name();
    for (const script::Member &m : cls.methods)
        method_edges(graph, cls, m, name + "." + m.name + m.descriptor);
}

bool load_library(ZfsSystem *files, Library &library) {
    for (const char *path : kLibraryVolumes) {
        auto v = std::make_unique<script::LoadedVolume>();
        if (!load_volume(files, path, *v, library.error))
            return false;
        for (const script::ClassFile &cls : v->classes)
            class_edges(library.graph, cls);
        library.volumes.push_back(std::move(v));
    }
    library.graph.node("SHOWN");
    library.ok = true;
    return true;
}

/* A shown constant and where the code first uses it. */
struct Shown {
    std::string cls;
    uint16_t index = 0;
    std::string context;
};

std::string label_of(const std::string &text) {
    const size_t at = text.find("/[label(");
    if (at == std::string::npos)
        return std::string();
    const size_t end = text.find(")]", at);
    return end == std::string::npos ? std::string() : text.substr(at + 8, end - at - 8);
}

/* Whether a text shows something: what is left without the tags /[...] of the message windows,
 * a label's name kept, holds a character other than a space or a line break. */
bool shows_something(const std::string &text) {
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '/' && i + 1 < text.size() && text[i + 1] == '[') {
            const size_t end = text.find(']', i);
            if (end == std::string::npos)
                return true;
            if (!label_of(text.substr(i, end - i + 1)).empty())
                return true;
            i = end;
            continue;
        }
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c > ' ' || c >= 0x80)
            return true;
    }
    return false;
}

/* The shown constants of the classes of a volume, in the order the code first loads them (the
 * library's own when volume is null). */
std::vector<Shown> shown_constants(const Library &library, const script::LoadedVolume *volume) {
    Graph graph = library.graph;
    Classes classes;
    for (const auto &v : library.volumes)
        for (const script::ClassFile &cls : v->classes)
            classes.add(cls);
    const std::vector<script::ClassFile> *own = volume ? &volume->classes : &library.volumes.back()->classes;
    bool in_library = false;
    for (const auto &v : library.volumes)
        in_library = in_library || v.get() == volume;
    if (volume && !in_library) {
        for (const script::ClassFile &cls : volume->classes) {
            classes.add(cls);
            class_edges(graph, cls);
        }
    }
    /* The call sites joined to the methods they reach. */
    const int shown = graph.node("SHOWN");
    const size_t named = graph.names.size();
    for (size_t id = 0; id < named; id++) {
        const std::string name = graph.names[id];
        const bool arg = name.rfind("A|", 0) == 0, result = name.rfind("Q|", 0) == 0;
        if (!arg && !result)
            continue;
        std::string call = name.substr(2);
        int slot = 0;
        if (arg) {
            const size_t bar = call.rfind('|');
            slot = std::atoi(call.c_str() + bar + 1);
            call.resize(bar);
        }
        const size_t paren = call.find('('), dot = call.rfind('.', paren);
        if (paren == std::string::npos || dot == std::string::npos)
            continue;
        const std::string owner = call.substr(0, dot), method = call.substr(dot + 1, paren - dot - 1),
                          descriptor = call.substr(paren);
        for (const auto &target : classes.targets(owner, method, descriptor)) {
            const std::string key = target.first + "." + method + descriptor;
            if (target.second->access & ACC_NATIVE) {
                for (const Sink &sink : kSinks)
                    if (arg && key == sink.method && slot == sink.slot)
                        graph.flow(sink.array ? graph.elem(static_cast<int>(id)) : static_cast<int>(id), shown);
                continue;
            }
            if (arg)
                graph.flow(static_cast<int>(id), graph.node("L|" + key + "|" + std::to_string(slot)));
            else
                graph.flow(graph.node("R|" + key), static_cast<int>(id));
        }
    }
    /* Everything from which "shown" is reached. */
    std::vector<std::vector<int>> back(graph.names.size());
    for (const auto &e : graph.edges)
        back[static_cast<size_t>(e.second)].push_back(e.first);
    std::vector<bool> reaches(graph.names.size(), false);
    std::vector<int> work = {shown};
    reaches[static_cast<size_t>(shown)] = true;
    while (!work.empty()) {
        const int n = work.back();
        work.pop_back();
        for (int from : back[static_cast<size_t>(n)])
            if (!reaches[static_cast<size_t>(from)]) {
                reaches[static_cast<size_t>(from)] = true;
                work.push_back(from);
            }
    }
    /* The order of the code, with the speaker the last label names. */
    std::vector<Shown> out;
    std::set<std::pair<std::string, uint16_t>> seen;
    for (const script::ClassFile &cls : *own) {
        if (cls.stub())
            continue;
        const std::string name = cls.name();
        for (const script::Member &m : cls.methods) {
            /* The developers' capture tool of the event scenes (Capture_SelectChr and the others), menus
             * in Japanese that only their debug menu opens. */
            if (!m.has_code || m.code_at + m.code_length > cls.size || m.name.rfind("Capture_", 0) == 0)
                continue;
            const uint8_t *code = cls.bytes + m.code_at;
            std::string speaker;
            for (size_t pc = 0; pc < m.code_length;) {
                const size_t n = instruction_length(code, m.code_length, pc);
                if (n == 0)
                    break;
                const uint8_t op = code[pc];
                if ((op == 0x12 || op == 0x13) && pc + n <= m.code_length) {
                    const uint16_t index = op == 0x12 ? code[pc + 1] : u16(code + pc + 1);
                    if (index < cls.constants.size() && cls.constants[index].tag == script::TAG_STRING) {
                        auto at = graph.ids.find("C|" + name + "|" + std::to_string(index));
                        const std::string &text = cls.utf8(cls.constants[index].a);
                        if (at != graph.ids.end() && reaches[static_cast<size_t>(at->second)]) {
                            const std::string label = label_of(text);
                            std::string context;
                            if (!label.empty()) {
                                context = "speaker's name";
                                speaker = zgc::decode_game_text(font(), label);
                            } else {
                                context = speaker.empty() ? name + "." + m.name : speaker;
                            }
                            if (shows_something(text) && seen.insert({name, index}).second)
                                out.push_back({name, index, context});
                            if (text.find("/[close()]") != std::string::npos)
                                speaker.clear();
                        }
                    }
                }
                pc += n;
            }
        }
    }
    return out;
}

/* ---- Tables of the scripts ---- */

std::string volume_table(const std::string &path) {
    const std::string lower = lower_text(path);
    const size_t slash = path.find_last_of('\\');
    std::string name = path.substr(slash + 1, path.size() - slash - 1 - 4);
    if (lower.rfind("data\\scene\\", 0) == 0)
        return "scenes/" + name + ".csv";
    return "scripts/" + name + ".csv";
}

bool is_script_text_volume(const std::string &path) {
    const std::string lower = lower_text(path);
    if (lower == "data\\system.evt" || lower == "data\\base.evt")
        return true;
    return lower.rfind("data\\scene\\", 0) == 0 && lower.size() > 15 &&
           lower.compare(lower.size() - 4, 4, ".evt") == 0 && lower.find('\\', 11) == std::string::npos;
}

std::string table_volume(const std::string &table) {
    if (table.rfind("scenes/", 0) == 0 && table.size() > 11)
        return "data\\scene\\" + table.substr(7, table.size() - 11) + ".evt";
    if (table.rfind("scripts/", 0) == 0 && table.size() > 12)
        return "data\\" + table.substr(8, table.size() - 12) + ".evt";
    return std::string();
}

/* ---- The program's text tables ---- */

struct Unit {
    const char *unit;
    const char *table;
    const char *what;
};

const Unit kUnits[] = {
    {"main", "menus.csv", "the main program"},
    {"ov01", "battle.csv", "the battle"},
    {"ov02", "title-and-terminal.csv", "the title and the terminal"},
    {"ov10", "card-game.csv", "the card game"},
    {"ov11", "casino.csv", "the casino"},
    {"ov12", "agws-game.csv", "the A.G.W.S. battle game"},
    {"ssd", "sound.csv", "the sound driver"},
};

struct Cell {
    const char *unit;
    const char *key;
    int size;
};

const Cell kCells[] = {
#include "x1_text_cells.inc"
};

int cell_size(const std::string &unit, const std::string &key) {
    for (const Cell &c : kCells)
        if (unit == c.unit && key == c.key)
            return c.size;
    return 0;
}

/* The entries of a table as the game reads them: every mounted file of its path, the lowest first,
 * each entry replacing the one below. */
std::vector<zgc::TableEntry> merged_table(ZfsSystem *files, const std::string &key) {
    std::vector<std::string> layers;
    for (int depth = 0; depth < 8; depth++) {
        ZfsFile *f = zfs_open_layer(files, key.c_str(), depth);
        if (!f)
            break;
        std::string text(static_cast<size_t>(zfs_size(f)), '\0');
        if (!text.empty() && zfs_read(f, 0, &text[0], static_cast<int64_t>(text.size())) != Z_OK)
            text.clear();
        zfs_close(f);
        layers.push_back(std::move(text));
    }
    std::vector<zgc::TableEntry> entries;
    std::map<std::string, size_t> at;
    for (size_t k = layers.size(); k-- > 0;) {
        for (zgc::TableEntry &e : zgc::parse_text_table(layers[k])) {
            auto known = at.find(e.key);
            if (known != at.end()) {
                const std::string source = entries[known->second].source;
                entries[known->second] = e;
                entries[known->second].source = source;
            } else {
                at[e.key] = entries.size();
                entries.push_back(std::move(e));
            }
        }
    }
    return entries;
}

std::string table_key(const Unit &u) {
    return std::string("text\\") + u.unit + ".en.txt";
}

void emit(void (*row)(void *, const ZGameTextRow *), void *user, const std::string &table, const std::string &id,
          const std::string &context, const std::string &text, const std::string &source) {
    ZGameTextRow r = {table.c_str(), id.c_str(), context.c_str(), text.c_str(), source.c_str()};
    row(user, &r);
}

} // namespace

int text_export(ZfsSystem *files, const char *const *paths, int path_count,
                void (*row)(void *user, const ZGameTextRow *row), void *user, char *error, size_t error_size) {
    if (!files || !row || (path_count > 0 && !paths))
        return Z_ERROR_INVALID_ARGUMENT;
    Library library;
    if (!load_library(files, library)) {
        copy_error(error, error_size, library.error);
        return Z_ERROR_NOT_FOUND;
    }
    int count = 0;
    std::vector<std::string> volumes;
    for (int i = 0; i < path_count; i++)
        if (paths[i] && is_script_text_volume(paths[i]))
            volumes.push_back(paths[i]);
    std::sort(volumes.begin(), volumes.end());
    for (const std::string &path : volumes) {
        const std::string lower = lower_text(path);
        const bool library_volume = lower == "data\\system.evt" || lower == "data\\base.evt";
        script::LoadedVolume own;
        const script::LoadedVolume *volume = nullptr;
        if (library_volume) {
            volume = library.volumes[lower == "data\\system.evt" ? 0 : 1].get();
        } else {
            std::string why;
            if (!load_volume(files, path, own, why))
                continue; /* not a script volume of the machine's form */
            volume = &own;
        }
        const std::string table = volume_table(path);
        for (const Shown &s : shown_constants(library, volume)) {
            const script::ClassFile *cls = nullptr;
            for (const script::ClassFile &c : volume->classes)
                if (!c.stub() && c.name() == s.cls)
                    cls = &c;
            if (!cls)
                continue;
            const std::string &bytes = cls->utf8(cls->constants[s.index].a);
            emit(row, user, table, s.cls + ":" + std::to_string(s.index), s.context,
                 zgc::decode_game_text(font(), bytes), path);
            count++;
        }
    }
    for (const Unit &u : kUnits) {
        const std::string key = table_key(u);
        for (const zgc::TableEntry &e : merged_table(files, key)) {
            std::string context = u.what;
            if (!e.source.empty())
                context += ", " + e.source;
            emit(row, user, u.table, e.key, context, zgc::decode_game_text(font(), e.bytes), key);
            count++;
        }
    }
    return count;
}

int text_import(ZfsSystem *files, const ZGameTextRow *rows, int count,
                void (*file)(void *user, const char *key, const void *data, size_t size),
                void (*problem)(void *user, int row, const char *text), void *user, char *error, size_t error_size) {
    if (!files || !file || count < 0 || (count > 0 && !rows))
        return Z_ERROR_INVALID_ARGUMENT;
    auto refuse = [&](int index, const std::string &why) {
        if (problem)
            problem(user, index, why.c_str());
    };
    /* The rows by their tables. */
    std::map<std::string, std::vector<int>> by_table;
    for (int i = 0; i < count; i++) {
        if (!rows[i].file || !rows[i].id || !rows[i].text) {
            refuse(i, "the row has no table, id or text");
            continue;
        }
        by_table[rows[i].file].push_back(i);
    }
    Library library;
    bool library_tried = false;
    for (const auto &table : by_table) {
        const std::string &name = table.first;
        const Unit *unit = nullptr;
        for (const Unit &u : kUnits)
            if (name == u.table)
                unit = &u;
        if (unit) {
            /* A table of the program: the entries the rows change, above the tables below. */
            const std::string key = table_key(*unit);
            std::map<std::string, zgc::TableEntry> entries;
            for (zgc::TableEntry &e : merged_table(files, key))
                entries[e.key] = e;
            std::string out = "# Entries of " + key + " that the text tables of mods change.\n";
            int changed = 0;
            for (int i : table.second) {
                auto at = entries.find(rows[i].id);
                if (at == entries.end()) {
                    refuse(i, std::string("the table ") + key + " has no entry " + rows[i].id);
                    continue;
                }
                std::string bytes, why;
                if (!zgc::encode_game_text(font(), rows[i].text, bytes, why)) {
                    refuse(i, why);
                    continue;
                }
                if (bytes == at->second.bytes)
                    continue;
                if (zgc::text_conversions(bytes) != zgc::text_conversions(at->second.bytes)) {
                    refuse(i, "the text has the conversions \"" + zgc::text_conversions(bytes) +
                                  "\" where the game passes \"" + zgc::text_conversions(at->second.bytes) +
                                  "\" (keep %d, %s and the others, in their order)");
                    continue;
                }
                const int size = cell_size(unit->unit, rows[i].id);
                if (size > 0 && bytes.size() > static_cast<size_t>(size)) {
                    refuse(i, "the text has " + std::to_string(bytes.size()) + " bytes and the game keeps it in " +
                                  std::to_string(size));
                    continue;
                }
                out += zgc::format_table_entry(rows[i].id, bytes) + "\n";
                changed++;
            }
            if (changed)
                file(user, key.c_str(), out.data(), out.size());
            continue;
        }
        const std::string path = table_volume(name);
        if (path.empty()) {
            for (int i : table.second)
                refuse(i, "the game has no text table " + name);
            continue;
        }
        if (!library_tried) {
            library_tried = true;
            if (!load_library(files, library)) {
                copy_error(error, error_size, library.error);
                return Z_ERROR_NOT_FOUND;
            }
        }
        const std::string lower = lower_text(path);
        script::LoadedVolume own;
        const script::LoadedVolume *volume = nullptr;
        if (lower == "data\\system.evt" || lower == "data\\base.evt") {
            volume = library.volumes[lower == "data\\system.evt" ? 0 : 1].get();
        } else {
            std::string why;
            if (!load_volume(files, path, own, why)) {
                for (int i : table.second)
                    refuse(i, why);
                continue;
            }
            volume = &own;
        }
        std::set<std::string> ids;
        for (const Shown &s : shown_constants(library, volume))
            ids.insert(s.cls + ":" + std::to_string(s.index));
        std::vector<script::LiteralEdit> edits;
        for (int i : table.second) {
            const std::string id = rows[i].id;
            if (!ids.count(id)) {
                refuse(i, "the script " + path + " shows no text " + id);
                continue;
            }
            const size_t colon = id.rfind(':');
            const std::string cls = id.substr(0, colon);
            const unsigned long index = std::strtoul(id.c_str() + colon + 1, nullptr, 10);
            std::string bytes, why;
            if (!zgc::encode_game_text(font(), rows[i].text, bytes, why)) {
                refuse(i, why);
                continue;
            }
            if (bytes.empty() || bytes.find('\0') != std::string::npos || bytes.size() + 1 > 0xFFFF) {
                refuse(i, "a text of a script has 1 to 65534 bytes and no {00}");
                continue;
            }
            edits.push_back({cls, index, bytes});
        }
        if (edits.empty())
            continue;
        std::vector<uint8_t> bytes;
        std::string why;
        size_t changed = 0;
        if (!script::replace_literals(*volume, edits, bytes, changed, why)) {
            for (int i : table.second)
                refuse(i, path + " cannot be written: " + why);
            continue;
        }
        if (changed)
            file(user, path.c_str(), bytes.data(), bytes.size());
    }
    return Z_OK;
}

const zgc::GameTextFont &game_text_font() {
    return font();
}

} // namespace x1
