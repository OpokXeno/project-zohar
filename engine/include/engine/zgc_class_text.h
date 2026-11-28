/* Class files of the script machines as text: a listing that a person reads and edits, and an
 * assembler that turns the listing back into the class file. The class files are those of the
 * Java virtual machine (version 45.3) with the instructions of zbc.h.
 *
 * The listing names every constant by its value: an instruction that pushes a text shows the text
 * in quotes, a call shows the class, the method and its descriptor, and a branch shows a label. The
 * assembler finds the constant of each value in the class's pool, or adds it at the end of the pool,
 * and lays the code out again: offsets, padding, the pool, the sizes of the attributes and the
 * stack and locals sizes of each method are computed. The listing ends with the pool as it is
 * stored, so that a listing nobody edited assembles back to the same bytes; without that section
 * the assembler builds a pool of its own. docs/base/script-forms.md describes the syntax.
 *
 * The assembler checks what it can before it writes a byte: every mnemonic, operand, label and
 * constant, the stack depth of every instruction along every path, and, with a finder, that the
 * methods and fields a class uses exist in the classes the machine would search. Errors name the
 * line of the listing. */
#ifndef ZOHAR_ZGC_CLASS_TEXT_H
#define ZOHAR_ZGC_CLASS_TEXT_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace zgc {

/* What a game's machine and loader make of a class file, where they differ from the format. */
struct ClassDialect {
    /* The machine pushes the operand of sipush without extending its sign: the listing shows the
     * value it pushes, 0 to 65535. */
    bool sipush_unsigned = false;
    /* The texts of the pool end with a zero byte that their length counts, which the loader
     * removes. The listing shows a text without it, and a text stored without one as "raw". */
    bool terminated_texts = false;
    /* The assembler refuses an instruction that zbc.h marks as not implemented by the machine. */
    bool implemented_only = false;
};

/* The members of a class that other classes may use, for the checks of the assembler: its super
 * class (empty for none), its methods as name and descriptor ("run()V") and its fields as name, a
 * space and descriptor ("count I"). */
struct ClassMembers {
    std::string super;
    std::set<std::string> methods;
    std::set<std::string> fields;
};

/* The members of a class by its name ("xeno/Stage"), or null when no class of that name is
 * loaded. */
using ClassFinder = std::function<const ClassMembers *(const std::string &name)>;

/* The name of a class file and its members. False, with the reason, for bytes that are no class
 * file. */
bool class_members(const uint8_t *data, size_t size, const ClassDialect &dialect, std::string &name,
                   ClassMembers &members, std::string &error);

/* The listing of a class file. title goes into the first comment line. False, with the reason, for
 * a class file the listing cannot show (a kind of constant, attribute or instruction that the
 * games' scripts never hold). */
bool class_to_text(const uint8_t *data, size_t size, const ClassDialect &dialect, const std::string &title,
                   std::string &text, std::string &error);

/* Assembles a listing. find, when set, gives the other classes for the checks of the method and
 * field references; the class of the listing is found by its new members. False, with the errors
 * one per line ("line 12: ..."), when the listing is refused. */
bool class_from_text(const std::string &text, const ClassDialect &dialect, const ClassFinder &find,
                     std::vector<uint8_t> &out, std::string &error);

/* One word of a line of a listing: a text in quotes (unquoted, escapes read) or a run of other
 * characters up to a blank or a quote. A ';' at the start of a word starts a comment that runs to
 * the end of the line. Shared by the listings of both games' scripts. */
struct ListingToken {
    std::string text;
    bool quoted = false;
};
/* The words of a line. False, with the reason, for a text without its closing quote or with a
 * malformed escape. */
bool listing_tokens(const std::string &line, std::vector<ListingToken> &tokens, std::string &error);

/* A text in the quotes of a listing: \n, \t, \r, \" and \\ for those bytes, \xHH (two hex digits)
 * for every other byte below 0x20 or from 0x7f, the rest as it is. Shared by the listings of both
 * games' scripts. */
std::string quote_text(const std::string &bytes);
/* The reverse of quote_text for the text between the quotes. False for a malformed escape. */
bool unquote_text(const std::string &text, std::string &bytes);

} // namespace zgc

#endif
