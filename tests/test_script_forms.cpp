/* The editable forms of the scripts of both games on the user's converted data (zgame.h,
 * ZGameModding.export_forms and import_forms):
 *
 *   - every script volume of Episode I and every script image and message library of Episode II
 *     exports its listings, and the listings imported without an edit give the same bytes;
 *   - an edited text and added instructions assemble into a file whose listing shows them, and
 *     the mod folder that holds the edited listing is written for a game run;
 *   - listings with an unknown instruction, a jump to a missing label, a call of a missing method
 *     and a stack that runs short are refused with the line of the fault.
 *
 *   test_script_forms <output folder> [<Episode I data folder> [<Episode II data folder>]]
 *
 * A game whose packs are absent is skipped; with neither, the test exits with 77. */
#include "x1_script_forms.h"
#include "x2_script_forms.h"

#include "engine/zgc_class_text.h"
#include "ztest.h"
#include "zohar/zfs.h"
#include "zohar/zgame.h"

#include <cctype>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#ifndef ZOHAR_X1_DATA_DIR
#define ZOHAR_X1_DATA_DIR "out/x1"
#endif
#ifndef ZOHAR_X2_DATA_DIR
#define ZOHAR_X2_DATA_DIR "out/x2"
#endif

extern "C" const ZGameModding x1_game_modding;
extern "C" const ZGameModding x2_game_modding;

namespace fs = std::filesystem;

namespace {

struct Forms {
    std::vector<std::string> names;
    std::vector<std::string> texts;
};

void take_form(void *user, const char *name, const void *data, size_t size) {
    Forms &f = *static_cast<Forms *>(user);
    f.names.push_back(name);
    f.texts.emplace_back(static_cast<const char *>(data), size);
}

struct Replaced {
    bool called = false;
    std::vector<uint8_t> bytes;
};

void take_replace(void *user, const void *data, size_t size) {
    Replaced &r = *static_cast<Replaced *>(user);
    r.called = true;
    const uint8_t *p = static_cast<const uint8_t *>(data);
    r.bytes.assign(p, p + size);
}

void ignore_entry(void *, const char *, const void *, size_t) {}

struct Files {
    ZfsSystem *fs = nullptr;
    ZpkPack *pack = nullptr;
    ~Files() {
        if (fs)
            zfs_destroy(fs);
    }
    bool open(const std::vector<std::string> &packs) {
        fs = zfs_create(0);
        for (const std::string &p : packs) {
            ZpkPack *mounted = nullptr;
            if (zfs_mount_pack(fs, p.c_str(), 0, &mounted) != Z_OK)
                return false;
            if (!pack)
                pack = mounted;
        }
        return true;
    }
    std::vector<std::string> keys(const char *suffix) const {
        std::vector<std::string> out;
        const size_t n = std::strlen(suffix);
        uint64_t count = zpk_entry_count(pack);
        for (uint64_t i = 0; i < count; i++) {
            ZpkEntryInfo info;
            if (zpk_entry_info(pack, i, &info) == 0 && info.key) {
                std::string key = info.key;
                if (key.size() > n && key.compare(key.size() - n, n, suffix) == 0)
                    out.push_back(key);
            }
        }
        return out;
    }
    bool read(const std::string &path, std::vector<uint8_t> &out) const {
        ZfsFile *f = zfs_open(fs, path.c_str());
        if (!f)
            return false;
        out.resize(static_cast<size_t>(zfs_size(f)));
        bool ok = out.empty() || zfs_read(f, 0, out.data(), static_cast<int64_t>(out.size())) == Z_OK;
        zfs_close(f);
        return ok;
    }
};

bool packs_present(const std::string &folder) {
    return fs::exists(fs::path(folder) / "main.zpk");
}

/* Export, then import the unedited forms: Z_OK and no new bytes. */
struct RoundTrip {
    int files = 0, forms = 0, failed = 0;
    double seconds = 0;
};

int import_forms(const ZGameModding &m, Files &files, const std::string &path, const std::vector<uint8_t> &data,
                 const Forms &forms, Replaced &replaced, std::string &error) {
    std::vector<ZGameFormFile> list;
    for (size_t i = 0; i < forms.names.size(); i++)
        list.push_back({forms.names[i].c_str(), forms.texts[i].data(), forms.texts[i].size()});
    char message[8192] = "";
    int result =
        m.import_forms(files.fs, path.c_str(), data.data(), data.size(), list.data(), static_cast<int>(list.size()),
                       take_replace, ignore_entry, &replaced, message, sizeof(message));
    error = message;
    return result;
}

void round_trip(const ZGameModding &m, Files &files, const std::vector<std::string> &paths, RoundTrip &out) {
    auto start = std::chrono::steady_clock::now();
    for (const std::string &path : paths) {
        std::vector<uint8_t> data;
        if (!files.read(path, data)) {
            std::fprintf(stderr, "%s: cannot read\n", path.c_str());
            out.failed++;
            continue;
        }
        Forms forms;
        char message[4096] = "";
        int count = m.export_forms(files.fs, path.c_str(), data.data(), data.size(), take_form, &forms, message,
                                   sizeof(message));
        if (count <= 0) {
            std::fprintf(stderr, "%s: no forms (%d): %s\n", path.c_str(), count, message);
            out.failed++;
            continue;
        }
        Replaced replaced;
        std::string error;
        int result = import_forms(m, files, path, data, forms, replaced, error);
        if (result != Z_OK || (replaced.called && replaced.bytes != data)) {
            std::fprintf(stderr, "%s: the unedited forms do not give the file back (%d): %s\n", path.c_str(), result,
                         error.c_str());
            out.failed++;
            continue;
        }
        out.files++;
        out.forms += count;
    }
    out.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

/* The text with the first occurrence of from replaced; false when there is none. */
bool replace_once(std::string &text, const std::string &from, const std::string &to, size_t start = 0) {
    size_t at = text.find(from, start);
    if (at == std::string::npos)
        return false;
    text.replace(at, from.size(), to);
    return true;
}

void write_file(const fs::path &path, const std::string &text) {
    fs::create_directories(path.parent_path());
    std::ofstream f(path, std::ios::binary);
    f << text;
}

bool refused_at_line(const ZGameModding &m, Files &files, const std::string &path, const std::vector<uint8_t> &data,
                     const Forms &forms, const char *what) {
    Replaced replaced;
    std::string error;
    int result = import_forms(m, files, path, data, forms, replaced, error);
    bool ok = result != Z_OK && !replaced.called && error.find("line ") != std::string::npos;
    std::printf("  refused (%s): %s\n", what, ok ? error.substr(error.find("line ")).c_str() : "NOT REFUSED");
    return ok;
}

} // namespace

namespace {

const char *const kX1Volume = "data\\scene\\ST2510.evt";
const char *const kX1Class = "ST2510.txt";
const char *const kX2Image = "cf\\sc1010.sb";
const char *const kX2Library = "cf\\en\\sc1010.sbl";

/* The text of the listing between the line that starts with head and the next ".end method". */
size_t method_at(const std::string &text, const std::string &head) {
    return text.find("\n" + head + "\n");
}

const std::string kEdited = "This line was edited by a mod.";
const std::string kAdded = "These words come from a mod.";

/* Episode I: in the place cf2510, the first text of one of the stage's messages is edited, and the
 * stage's init starts a new method in a thread of its own that shows that message. */
void x1_edits(Files &files, const fs::path &out) {
    const ZGameModding &m = x1_game_modding;
    std::vector<uint8_t> data;
    ZTEST_CHECK(files.read(kX1Volume, data));
    Forms forms;
    char message[4096] = "";
    ZTEST_CHECK(
        m.export_forms(files.fs, kX1Volume, data.data(), data.size(), take_form, &forms, message, sizeof(message)) > 0);
    size_t which = forms.names.size();
    for (size_t i = 0; i < forms.names.size(); i++)
        if (forms.names[i] == kX1Class)
            which = i;
    ZTEST_CHECK(which < forms.names.size());
    if (which >= forms.names.size())
        return;
    const std::string original = forms.texts[which];
    std::string text = original;

    /* The message's first text: the second ldc of a text before the store into the field. */
    size_t store = text.find("putfield ST2510.kagi");
    ZTEST_CHECK(store != std::string::npos);
    size_t second = text.rfind("    ldc \"", store);
    size_t first = second == std::string::npos ? second : text.rfind("    ldc \"", second - 1);
    ZTEST_CHECK(first != std::string::npos);
    size_t end = text.find('\n', first);
    text.replace(first, end - first, "    ldc " + zgc::quote_text(kEdited));

    /* A new method, and its start at the end of init. */
    const std::string added = ".method modMessage()V\n"
                              "    .limit stack 1\n"
                              "    .limit locals 1\n"
                              "    bipush 60\n"
                              "    invokestatic xeno/vm/System.sleep(I)V\n"
                              "    aload_0\n"
                              "    aload_0\n"
                              "    getfield ST2510.kagi [Ljava/lang/String;\n"
                              "    invokevirtual ST2510.nwin([Ljava/lang/String;)V\n"
                              "    return\n"
                              ".end method\n\n";
    size_t init = method_at(text, ".method init()V");
    ZTEST_CHECK(init != std::string::npos);
    size_t init_end = text.find(".end method", init);
    size_t last_return = text.rfind("    return\n", init_end);
    ZTEST_CHECK(last_return != std::string::npos && last_return > init);
    text.insert(last_return,
                "    aload_0\n"
                "    ldc \"modMessage\"\n"
                "    invokestatic xeno/vm/Thread.create(Ljava/lang/Object;Ljava/lang/String;)Lxeno/vm/Thread;\n"
                "    invokevirtual xeno/vm/Thread.start()V\n");
    text.insert(text.find("\n.pool") + 1, added);

    Forms edited = forms;
    edited.texts[which] = text;
    Replaced replaced;
    std::string error;
    ZTEST_CHECK_EQ(import_forms(m, files, kX1Volume, data, edited, replaced, error), Z_OK);
    if (!error.empty())
        std::fprintf(stderr, "%s\n", error.c_str());
    ZTEST_CHECK(replaced.called && replaced.bytes != data);
    if (!replaced.called)
        return;
    /* The new volume's listing holds the edits, and its other classes are the same. */
    Forms again;
    ZTEST_CHECK(m.export_forms(files.fs, kX1Volume, replaced.bytes.data(), replaced.bytes.size(), take_form, &again,
                               message, sizeof(message)) == static_cast<int>(forms.names.size()));
    for (size_t i = 0; i < again.names.size() && i < forms.names.size(); i++) {
        if (i == which) {
            /* A text added past constant 255 is loaded with ldc_w. */
            ZTEST_CHECK(again.texts[i].find(" " + zgc::quote_text(kEdited) + "\n") != std::string::npos);
            ZTEST_CHECK(again.texts[i].find(".method modMessage()V") != std::string::npos);
            /* The assembler raised the stack size the listing gave. */
            ZTEST_CHECK(again.texts[i].find(".method modMessage()V\n    .limit stack 2\n") != std::string::npos);
        } else {
            ZTEST_CHECK(again.texts[i] == forms.texts[i]);
        }
    }
    std::printf("x1: the edited %s assembles, %zu bytes (was %zu)\n", kX1Volume, replaced.bytes.size(), data.size());

    /* The mod of the game run. */
    const fs::path mod = out / "x1_script_mod";
    fs::remove_all(mod);
    write_file(mod / "mod.toml",
               "id = \"script-forms-test\"\nname = \"Script forms test\"\nversion = \"1\"\ngame = \"x1\"\n");
    write_file(mod / "files/data/scene/ST2510.evt.edit" / kX1Class, text);

    /* Refusals, each with the line of the fault. */
    auto refuse = [&](const std::string &bad, const char *what) {
        Forms f = forms;
        f.texts[which] = bad;
        ZTEST_CHECK(refused_at_line(m, files, kX1Volume, data, f, what));
    };
    std::string bad = original;
    replace_once(bad, "\n    return\n", "\n    frobnicate\n    return\n");
    refuse(bad, "an unknown instruction");
    bad = original;
    replace_once(bad, "\n    return\n", "\n    goto Nowhere\n");
    refuse(bad, "a jump to a missing label");
    bad = original;
    replace_once(bad, "\n    return\n", "\n    aload_0\n    invokevirtual ST2510.noSuchMethod()V\n    return\n");
    refuse(bad, "a call of a missing method");
    bad = original;
    replace_once(bad, "\n    return\n", "\n    pop\n    return\n");
    refuse(bad, "a stack that runs short");
    bad = original;
    replace_once(bad, "\n    return\n", "\n    iconst_1\n    return\n", original.find(".method init()V"));
    replace_once(bad, "\n    return\n.end method", "\n    nop\n.end method", original.find(".method init()V"));
    refuse(bad, "code that runs past its end");
}

/* Episode II: in the place 1010, a text of the place's library is edited and a new one added, and
 * instructions added after the place's set-up show the edited text in a message window and wait
 * there. */
void x2_edits(Files &files, const fs::path &out) {
    const ZGameModding &m = x2_game_modding;
    std::vector<uint8_t> image, library;
    ZTEST_CHECK(files.read(kX2Image, image));
    ZTEST_CHECK(files.read(kX2Library, library));
    Forms image_forms, library_forms;
    char message[4096] = "";
    ZTEST_CHECK_EQ(m.export_forms(files.fs, kX2Image, image.data(), image.size(), take_form, &image_forms, message,
                                  sizeof(message)),
                   1);
    ZTEST_CHECK_EQ(m.export_forms(files.fs, kX2Library, library.data(), library.size(), take_form, &library_forms,
                                  message, sizeof(message)),
                   1);
    if (image_forms.texts.empty() || library_forms.texts.empty())
        return;
    /* Entry 4 gets new words after its speaker tag "[...]". */
    std::string text = library_forms.texts[0];
    size_t line = text.find("\n4 \"");
    ZTEST_CHECK(line != std::string::npos);
    if (line == std::string::npos)
        return;
    size_t tag_end = text.find(']', line);
    size_t line_end = text.find('\n', line + 1);
    ZTEST_CHECK(tag_end != std::string::npos && tag_end < line_end);
    text.replace(tag_end + 1, line_end - tag_end - 1, kEdited + "\"");
    /* And a new entry. */
    size_t count = 0;
    for (size_t at = text.find("\n0 \""); at != std::string::npos; at = text.find('\n', at + 1))
        if (at + 1 < text.size() && std::isdigit(static_cast<unsigned char>(text[at + 1])))
            count++;
    text += std::to_string(count) + " " + zgc::quote_text(kAdded) + "\n";
    Forms edited_library = library_forms;
    edited_library.texts[0] = text;
    Replaced new_library;
    std::string error;
    ZTEST_CHECK_EQ(import_forms(m, files, kX2Library, library, edited_library, new_library, error), Z_OK);
    ZTEST_CHECK(new_library.called);

    /* The image shows entry 4 after its first call. */
    std::string listing = image_forms.texts[0];
    char key4[32], key_new[32];
    std::snprintf(key4, sizeof(key4), "0x%x", 0x200000 + 4);
    std::snprintf(key_new, sizeof(key_new), "0x%zx", 0x200000 + count);
    auto show = [](const char *key) {
        return std::string("    push4 4\n    push_1\n    push6 ") + key +
               "\n    push_3\n    push4 2\n    call_native talk.msgDtl\n    drop\n";
    };
    size_t call = listing.find("\n    call L");
    ZTEST_CHECK(call != std::string::npos);
    size_t after = listing.find('\n', call + 1) + 1;
    listing.insert(after, show(key4) + "    push_0\n    call_native talk.wait\n    drop\n");
    Forms edited_image = image_forms;
    edited_image.texts[0] = listing;
    Replaced new_image;
    ZTEST_CHECK_EQ(import_forms(m, files, kX2Image, image, edited_image, new_image, error), Z_OK);
    if (!error.empty())
        std::fprintf(stderr, "%s\n", error.c_str());
    ZTEST_CHECK(new_image.called && new_image.bytes.size() == image.size() + 2 * 20);
    if (new_image.called) {
        /* The listing of the new image has the calls, and every label kept its instruction. */
        Forms again;
        m.export_forms(files.fs, kX2Image, new_image.bytes.data(), new_image.bytes.size(), take_form, &again, message,
                       sizeof(message));
        ZTEST_CHECK(!again.texts.empty() &&
                    again.texts[0].find(std::string("push6 ") + key4 + "    ; 4: ") != std::string::npos);
    }
    std::printf("x2: the edited %s and %s assemble\n", kX2Image, kX2Library);

    const fs::path mod = out / "x2_script_mod";
    fs::remove_all(mod);
    write_file(mod / "mod.toml",
               "id = \"script-forms-test\"\nname = \"Script forms test\"\nversion = \"1\"\ngame = \"x2\"\n");
    write_file(mod / "files/cf/sc1010.sb.edit/script.txt", listing);
    write_file(mod / "files/cf/en/sc1010.sbl.edit/text.txt", text);

    /* The strings hooks over the libraries. */
    int strings =
        m.script_strings(kX2Library, library.data(), library.size(), nullptr, nullptr, message, sizeof(message));
    ZTEST_CHECK_EQ(strings, static_cast<int>(count));
    struct Out {
        std::vector<uint8_t> bytes;
    } replaced_out;
    auto take = [](void *user, const void *d, size_t n) {
        auto &o = *static_cast<Out *>(user);
        o.bytes.assign(static_cast<const uint8_t *>(d), static_cast<const uint8_t *>(d) + n);
    };
    ZTEST_CHECK_EQ(m.script_replace(kX2Library, library.data(), library.size(), "library", 0, "x", 1, nullptr, take,
                                    nullptr, &replaced_out, message, sizeof(message)),
                   Z_OK);
    ZTEST_CHECK_EQ(m.script_strings(kX2Library, replaced_out.bytes.data(), replaced_out.bytes.size(), nullptr, nullptr,
                                    message, sizeof(message)),
                   static_cast<int>(count));
    const uint32_t wrong = 0;
    ZTEST_CHECK(m.script_replace(kX2Library, library.data(), library.size(), "library", 0, "x", 1, &wrong, take,
                                 nullptr, &replaced_out, message, sizeof(message)) != Z_OK);

    /* Refusals. */
    auto refuse = [&](const std::string &bad, const char *what) {
        Forms f = image_forms;
        f.texts[0] = bad;
        ZTEST_CHECK(refused_at_line(m, files, kX2Image, image, f, what));
    };
    std::string bad = image_forms.texts[0];
    replace_once(bad, "\n    drop\n", "\n    frobnicate\n");
    refuse(bad, "an unknown instruction");
    bad = image_forms.texts[0];
    replace_once(bad, "\n    call L", "\n    call Nowhere\n    call L");
    refuse(bad, "a call of a missing label");
    Forms f = library_forms;
    f.texts[0] = library_forms.texts[0] + "999 \"a gap\"\n";
    ZTEST_CHECK(refused_at_line(m, files, kX2Library, library, f, "an entry after a gap"));
}

} // namespace

int main(int argc, char **argv) {
    const fs::path out = fs::path(argc > 1 ? argv[1] : ".") / "script_forms_work";
    const std::string x1_dir = argc > 2 ? argv[2] : ZOHAR_X1_DATA_DIR;
    const std::string x2_dir = argc > 3 ? argv[3] : ZOHAR_X2_DATA_DIR;
    std::error_code ec;
    fs::create_directories(out, ec);
    const bool x1 = packs_present(x1_dir), x2 = packs_present(x2_dir);
    if (!x1 && !x2) {
        std::printf("no converted data of either game: skipped\n");
        return 77;
    }
    if (x1) {
        Files files;
        ZTEST_CHECK(files.open({x1_dir + "/main.zpk"}));
        RoundTrip rt;
        round_trip(x1_game_modding, files, files.keys(".evt"), rt);
        std::printf("x1: %d script volumes, %d class listings, %d failed, %.1f s\n", rt.files, rt.forms, rt.failed,
                    rt.seconds);
        ZTEST_CHECK_EQ(rt.failed, 0);
        ZTEST_CHECK(rt.files > 0);
        x1_edits(files, out);
    }
    if (x2) {
        Files files;
        ZTEST_CHECK(files.open({x2_dir + "/main.zpk"}));
        std::vector<std::string> paths;
        int images = 0, libraries = 0;
        for (const char *suffix : {".sb", ".bin", ".sbl"})
            for (const std::string &k : files.keys(suffix)) {
                std::vector<uint8_t> bytes;
                if (!files.read(k, bytes))
                    continue;
                if (x2::is_script_image(bytes.data(), bytes.size()))
                    images++;
                else if (x2::is_message_library(bytes.data(), bytes.size()))
                    libraries++;
                else
                    continue;
                paths.push_back(k);
            }
        RoundTrip rt;
        round_trip(x2_game_modding, files, paths, rt);
        std::printf("x2: %d script images and %d message libraries, %d failed, %.1f s\n", images, libraries, rt.failed,
                    rt.seconds);
        ZTEST_CHECK_EQ(rt.failed, 0);
        ZTEST_CHECK(rt.files > 0);
        x2_edits(files, out);
    }
    ZTEST_END();
}
