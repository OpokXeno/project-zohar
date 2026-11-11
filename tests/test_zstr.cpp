/* The interface strings: lookup with the English fallback, placeholders, language files with
 * bad input, the check of a file against the keys and the sorted key list. */
#include "zohar/zstr.h"
#include "ztest.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {

const ZstrEntry kTable[] = {
    {"test.hello", "Hello"},
    {"test.count", "{1} of {2} done"},
    {"test.brace", "{{literal}} and {1}"},
    {"test.only_english", "Only in English"},
};

struct Problems {
    std::vector<int> kinds;
    std::vector<std::string> keys;
    std::vector<int> lines;
};

void collect(void *user, int kind, const char *key, int line, const char *message) {
    Problems *p = static_cast<Problems *>(user);
    p->kinds.push_back(kind);
    p->keys.push_back(key);
    p->lines.push_back(line);
    (void)message;
}

int count_kind(const Problems &p, int kind) {
    int n = 0;
    for (int k : p.kinds)
        n += k == kind;
    return n;
}

bool has_key(const Problems &p, int kind, const char *key) {
    for (size_t i = 0; i < p.kinds.size(); i++) {
        if (p.kinds[i] == kind && p.keys[i] == key)
            return true;
    }
    return false;
}

std::string format(const char *key, std::vector<const char *> args) {
    char out[256];
    zstr_format(out, sizeof(out), key, args.data(), static_cast<int>(args.size()));
    return out;
}

bool write_file(const std::string &path, const std::string &text) {
    std::FILE *f = std::fopen(path.c_str(), "wb");
    if (!f)
        return false;
    std::fwrite(text.data(), 1, text.size(), f);
    return std::fclose(f) == 0;
}

} // namespace

int main(int argc, char **argv) {
    std::string folder = argc > 1 ? argv[1] : ".";
    zstr_add_table(kTable, 4);

    /* ---- English: the compiled-in texts, the key itself for an unknown key ---- */
    ZTEST_CHECK_STR(zstr_language(), "en");
    ZTEST_CHECK_STR(zstr_get("test.hello"), "Hello");
    ZTEST_CHECK_STR(zstr_get("test.unknown"), "test.unknown");
    ZTEST_CHECK(zstr_known("test.hello"));
    ZTEST_CHECK(!zstr_known("test.unknown"));
    ZTEST_CHECK(zstr_english("test.unknown") == nullptr);
    ZTEST_CHECK_STR(format("test.count", {"3", "7"}).c_str(), "3 of 7 done");
    ZTEST_CHECK_STR(format("test.brace", {"x"}).c_str(), "{literal} and x");
    ZTEST_CHECK_STR(format("test.count", {"3"}).c_str(), "3 of {2} done"); /* a missing argument stays visible */
    char small[6];
    ZTEST_CHECK_EQ(zstr_format(small, sizeof(small), "test.hello", nullptr, 0), 5u);
    ZTEST_CHECK_STR(small, "Hello");
    ZTEST_CHECK_EQ(zstr_format(small, 3, "test.hello", nullptr, 0), 5u);
    ZTEST_CHECK_STR(small, "He");

    /* A table given again keeps the first text, and a copied text may be replaced. */
    const ZstrEntry again[] = {{"test.hello", "Hi"}};
    zstr_add_table(again, 1);
    ZTEST_CHECK_STR(zstr_get("test.hello"), "Hello");
    zstr_add("test.hello", "Copied");
    ZTEST_CHECK_STR(zstr_get("test.hello"), "Hello");
    zstr_add("test.described", "First description");
    zstr_add("test.described", "Second description");
    ZTEST_CHECK_STR(zstr_get("test.described"), "Second description");

    /* ---- The key list is sorted ---- */
    ZTEST_CHECK_EQ(zstr_count(), 5);
    ZTEST_CHECK_STR(zstr_key_at(0), "test.brace");
    ZTEST_CHECK_STR(zstr_key_at(4), "test.only_english");
    ZTEST_CHECK(zstr_key_at(5) == nullptr);

    /* ---- A language: quoted keys and tables, a byte order mark, fallback to English ---- */
    const std::string language = "\xEF\xBB\xBF# a comment\n"
                                 "\"test.hello\" = \"Hola\"\n"
                                 "\"test.count\" = \"{2}: {1} hechos\"\n" /* the order may change */
                                 "[test]\n"
                                 "brace = \"{1} y {{literal}}\"\n"
                                 "described = \"Descripción\"\n";
    Problems p;
    ZTEST_CHECK_EQ(zstr_load_text("xx", language.data(), language.size(), collect, &p), Z_OK);
    ZTEST_CHECK_EQ(static_cast<int>(p.kinds.size()), 0);
    ZTEST_CHECK_STR(zstr_language(), "xx");
    const char *hola = zstr_get("test.hello");
    ZTEST_CHECK_STR(hola, "Hola");
    ZTEST_CHECK_STR(format("test.count", {"3", "7"}).c_str(), "7: 3 hechos");
    ZTEST_CHECK_STR(format("test.brace", {"x"}).c_str(), "x y {literal}");
    ZTEST_CHECK_STR(zstr_get("test.described"), "Descripción");
    ZTEST_CHECK_STR(zstr_get("test.only_english"), "Only in English");
    ZTEST_CHECK_STR(zstr_english("test.hello"), "Hello");

    /* ---- Bad input: a syntax error changes nothing ---- */
    const std::string broken = "\"test.hello\" = \"Hallo\"\n\"test.count\" = \n";
    p = Problems();
    ZTEST_CHECK_EQ(zstr_load_text("yy", broken.data(), broken.size(), collect, &p), Z_ERROR_FORMAT);
    ZTEST_CHECK_EQ(count_kind(p, ZSTR_PROBLEM_SYNTAX), 1);
    ZTEST_CHECK(p.lines.size() == 1 && p.lines[0] == 2);
    ZTEST_CHECK_STR(zstr_language(), "xx");
    ZTEST_CHECK_STR(zstr_get("test.hello"), "Hola");
    /* A key given twice is a TOML error too. */
    const std::string twice = "\"test.hello\" = \"A\"\n\"test.hello\" = \"B\"\n";
    ZTEST_CHECK_EQ(zstr_load_text("yy", twice.data(), twice.size(), nullptr, nullptr), Z_ERROR_FORMAT);
    /* A text that is not UTF-8 (a file saved as Latin-1) is left out. */
    const std::string latin1 = "\"test.hello\" = \"Ol\xE1\"\n\"test.count\" = \"{1} \xC3\xA9 {2}\"\n";
    p = Problems();
    ZTEST_CHECK_EQ(zstr_load_text("yy", latin1.data(), latin1.size(), collect, &p), Z_OK);
    ZTEST_CHECK(has_key(p, ZSTR_PROBLEM_ENCODING, "test.hello"));
    ZTEST_CHECK_EQ(static_cast<int>(p.kinds.size()), 1);
    ZTEST_CHECK_STR(zstr_get("test.hello"), "Hello");
    ZTEST_CHECK_STR(format("test.count", {"a", "b"}).c_str(), "a \xC3\xA9 b");
    ZTEST_CHECK_EQ(zstr_load_text("xx", language.data(), language.size(), nullptr, nullptr), Z_OK);

    /* ---- Bad strings are left out and fall back to English ---- */
    const std::string partly = "\"test.hello\" = 12\n"              /* not a text */
                               "\"test.only_english\" = \"\"\n"     /* empty */
                               "\"test.count\" = \"{1} hechos\"\n"  /* a placeholder lost */
                               "\"test.brace\" = \"{1} {2} {3}\"\n" /* placeholders added */
                               "\"test.described\" = [\"a\"]\n"     /* an array */
                               "\"test.new\" = \"Nueva\"\n";        /* a key the program lacks */
    p = Problems();
    ZTEST_CHECK_EQ(zstr_load_text("zz", partly.data(), partly.size(), collect, &p), Z_OK);
    ZTEST_CHECK_EQ(count_kind(p, ZSTR_PROBLEM_NOT_TEXT), 2);
    ZTEST_CHECK_EQ(count_kind(p, ZSTR_PROBLEM_EMPTY), 1);
    ZTEST_CHECK_EQ(count_kind(p, ZSTR_PROBLEM_PLACEHOLDERS), 2);
    ZTEST_CHECK(has_key(p, ZSTR_PROBLEM_PLACEHOLDERS, "test.count"));
    ZTEST_CHECK_STR(zstr_language(), "zz");
    ZTEST_CHECK_STR(zstr_get("test.hello"), "Hello");
    ZTEST_CHECK_STR(zstr_get("test.only_english"), "Only in English");
    ZTEST_CHECK_STR(format("test.count", {"3", "7"}).c_str(), "3 of 7 done");
    ZTEST_CHECK_STR(zstr_get("test.new"), "Nueva");
    /* The text returned by the language before stays valid. */
    ZTEST_CHECK_STR(hola, "Hola");

    /* A translation that comes before its English text is checked once the text is there. */
    zstr_add("test.later", "{1} later");
    const std::string early = "\"test.early\" = \"temprano {1}\"\n\"test.later\" = \"después\"\n";
    ZTEST_CHECK_EQ(zstr_load_text("ee", early.data(), early.size(), nullptr, nullptr), Z_OK);
    ZTEST_CHECK_STR(zstr_get("test.later"), "{1} later"); /* the placeholder was lost */
    zstr_add("test.early", "early {1}");
    ZTEST_CHECK_STR(zstr_get("test.early"), "temprano {1}");
    zstr_add("test.early", "early");
    ZTEST_CHECK_STR(zstr_get("test.early"), "early"); /* the English text changed its placeholders */

    zstr_use_english();
    ZTEST_CHECK_STR(zstr_language(), "en");
    ZTEST_CHECK_STR(zstr_get("test.hello"), "Hello");

    /* ---- Files: missing, the language's name, the check against the keys ---- */
    std::string path = folder + "/test_zstr_language.toml";
    ZTEST_CHECK_EQ(zstr_load_file("xx", (folder + "/no_such_language.toml").c_str(), nullptr, nullptr),
                   Z_ERROR_NOT_FOUND);
    ZTEST_CHECK_EQ(zstr_check_file((folder + "/no_such_language.toml").c_str(), nullptr, nullptr), Z_ERROR_NOT_FOUND);
    ZTEST_CHECK(write_file(path, "\"language.name\" = \"Prueba\"\n"
                                 "\"test.hello\" = \"Hola\"\n"
                                 "\"test.count\" = \"{1} hechos\"\n"
                                 "\"test.extra\" = \"De sobra\"\n"));
    char name[32];
    ZTEST_CHECK_EQ(zstr_file_language_name(path.c_str(), name, sizeof(name)), Z_OK);
    ZTEST_CHECK_STR(name, "Prueba");
    p = Problems();
    int problems = zstr_check_file(path.c_str(), collect, &p);
    /* language.name and test.extra are unknown here, test.count lost a placeholder, and every
     * other key of the program is missing, test.count not among them (reported once). */
    ZTEST_CHECK(has_key(p, ZSTR_PROBLEM_UNKNOWN, "test.extra"));
    ZTEST_CHECK(has_key(p, ZSTR_PROBLEM_UNKNOWN, "language.name"));
    ZTEST_CHECK(has_key(p, ZSTR_PROBLEM_PLACEHOLDERS, "test.count"));
    ZTEST_CHECK(!has_key(p, ZSTR_PROBLEM_MISSING, "test.count"));
    ZTEST_CHECK(!has_key(p, ZSTR_PROBLEM_MISSING, "test.hello"));
    ZTEST_CHECK(has_key(p, ZSTR_PROBLEM_MISSING, "test.brace"));
    ZTEST_CHECK_EQ(count_kind(p, ZSTR_PROBLEM_MISSING), zstr_count() - 2);
    ZTEST_CHECK_EQ(problems, static_cast<int>(p.kinds.size()));
    ZTEST_CHECK_STR(zstr_language(), "en"); /* a check changes nothing */
    ZTEST_CHECK_EQ(zstr_load_file("pr", path.c_str(), nullptr, nullptr), Z_OK);
    ZTEST_CHECK_STR(zstr_get("test.hello"), "Hola");
    std::remove(path.c_str());
    ZTEST_END();
}
