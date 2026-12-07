/* Episode I's terminal (U.M.N.) as data tables: see x1_terminal_tables.h. */
#include "x1_terminal_tables.h"

#include "x1_text_forms.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace x1 {

namespace {

using zgc::DataField;
using zgc::FieldType;

bool read_game_file(ZfsSystem *files, const std::string &path, std::vector<uint8_t> &data) {
    ZfsFile *f = zfs_open(files, path.c_str());
    if (!f)
        return false;
    data.resize(static_cast<size_t>(zfs_size(f)));
    const bool ok = zfs_read(f, 0, data.data(), static_cast<int64_t>(data.size())) == Z_OK;
    zfs_close(f);
    return ok;
}

/* The end of a text of the game's font at at: its zero byte, the operands of the control codes
 * (which may be zero) stepped over as the game's readers step over them. */
size_t text_end(const std::vector<uint8_t> &data, size_t at, size_t limit) {
    limit = std::min(limit, data.size());
    while (at < limit && data[at] != 0) {
        if (data[at] < 0x20)
            at += std::max<size_t>(1, zgc::game_text_control_size(game_text_font(), data.data() + at, limit - at));
        else
            at++;
    }
    return std::min(at, limit);
}

std::string bytes_of(const std::vector<uint8_t> &data, size_t from, size_t to) {
    return std::string(reinterpret_cast<const char *>(data.data() + from), to - from);
}

std::string readable(const std::string &bytes) {
    return zgc::decode_game_text(game_text_font(), bytes);
}

/* The bytes of an edited text, or false with the reason. */
bool game_bytes(const std::string &text, std::string &bytes, std::string &why) {
    if (!zgc::encode_game_text(game_text_font(), text, bytes, why))
        return false;
    std::vector<uint8_t> check(bytes.begin(), bytes.end());
    check.push_back(0);
    if (text_end(check, 0, check.size()) != bytes.size()) {
        why = "the text holds a zero byte, or a control code whose operands run past its end";
        return false;
    }
    return true;
}

size_t align(size_t value, size_t to) {
    return (value + to - 1) / to * to;
}

uint32_t u32_at(const std::vector<uint8_t> &data, size_t at) {
    return at + 4 <= data.size() ? zgc::read_le(data.data() + at, 4) : 0;
}

const char kHeaderList[] = "data\\umn\\header.lst";
const char kDbHeader[] = "data\\umn\\dbheader.lst";
const char kPluginText[] = "data\\endou\\umn\\umntxt.bin";
const char kHistoryTree[] = "data\\endou\\umn\\histree.bin";
const size_t kPageHeader = 0x60;      /* the header of a page (a .uml file) */
const size_t kPageFileRoom = 0x80000; /* half the page loader's file area, the rest for its output */
const int kPictures = 8;

/* ---- Pages: data\umn\NNNN.uml ----
 *
 * A 96-byte header (the magic "UML", a background colour, and from 32 eight entries of a picture
 * table: the offset of a JPEG picture in the file, or 0, and its place), then the page's text up
 * to a zero byte, then the pictures. */

std::string page_path(int number) {
    char path[32];
    std::snprintf(path, sizeof(path), "data\\umn\\%04d.uml", number);
    return path;
}

/* The start of the pictures: the smallest offset of the table, the file's end without one. */
size_t pictures_start(const std::vector<uint8_t> &data) {
    size_t start = data.size();
    for (int i = 0; i < kPictures; i++) {
        const uint32_t offset = u32_at(data, 32 + static_cast<size_t>(i) * 8);
        if (offset >= kPageHeader && offset < start)
            start = offset;
    }
    return start;
}

bool page_text(const std::vector<uint8_t> &data, std::string &text) {
    if (data.size() < kPageHeader || std::memcmp(data.data(), "UML", 3) != 0)
        return false;
    text = bytes_of(data, kPageHeader, text_end(data, kPageHeader, pictures_start(data)));
    return true;
}

/* Writes a page with another text: in place when it fits before the pictures, else the pictures
 * move behind it, 16-byte aligned, and the table follows them. */
bool set_page_text(std::vector<uint8_t> &data, const std::string &bytes, std::string &why) {
    const size_t start = pictures_start(data);
    const size_t room = start - kPageHeader;
    std::vector<uint8_t> out(data.begin(), data.begin() + kPageHeader);
    out.insert(out.end(), bytes.begin(), bytes.end());
    out.push_back(0);
    if (out.size() <= start) {
        out.resize(start, 0);
    } else {
        out.resize(align(out.size(), 16), 0);
        const uint32_t moved = static_cast<uint32_t>(out.size() - start);
        for (int i = 0; i < kPictures; i++) {
            const size_t at = 32 + static_cast<size_t>(i) * 8;
            const uint32_t offset = u32_at(data, at);
            if (offset >= kPageHeader)
                zgc::write_le(out.data() + at, 4, offset + moved);
        }
    }
    (void)room;
    out.insert(out.end(), data.begin() + static_cast<long>(start), data.end());
    if (out.size() > kPageFileRoom) {
        why = "the page takes " + std::to_string(out.size()) + " bytes, the game's page area holds " +
              std::to_string(kPageFileRoom);
        return false;
    }
    data = std::move(out);
    return true;
}

/* ---- Lists of records: header.lst (the mails) and dbheader.lst (the keywords) ----
 *
 * Records one after another: a 32-bit size of the rest of the record, a 32-bit id, a copy of the
 * 96-byte header of the record's page, then texts each ended by a zero byte (the mails: subject
 * and sender; the keywords: the title and a line the game does not read), zero bytes to a 4-byte
 * boundary. A size of 0 ends the list. */

struct ListRecord {
    size_t start, end; /* the record, size word included */
    uint32_t id;
    std::vector<std::pair<size_t, size_t>> texts; /* each text's bytes */
};

std::vector<ListRecord> list_records(const std::vector<uint8_t> &data, int texts) {
    std::vector<ListRecord> records;
    for (size_t at = 0; at + 8 <= data.size();) {
        const uint32_t size = u32_at(data, at);
        if (size == 0 || at + 4 + size > data.size() || size < 4 + kPageHeader)
            break;
        ListRecord r;
        r.start = at;
        r.end = at + 4 + size;
        r.id = u32_at(data, at + 4);
        size_t t = at + 8 + kPageHeader;
        for (int k = 0; k < texts && t < r.end; k++) {
            const size_t e = text_end(data, t, r.end);
            r.texts.push_back({t, e});
            t = e + 1;
        }
        if (static_cast<int>(r.texts.size()) < texts)
            break;
        records.push_back(r);
        at = r.end;
    }
    return records;
}

/* The record again with other texts; the bytes after the last text stay. */
std::vector<uint8_t> rebuilt_record(const std::vector<uint8_t> &data, const ListRecord &r,
                                    const std::vector<std::string> &texts) {
    std::vector<uint8_t> out(data.begin() + static_cast<long>(r.start),
                             data.begin() + static_cast<long>(r.start + 8 + kPageHeader));
    for (const std::string &t : texts) {
        out.insert(out.end(), t.begin(), t.end());
        out.push_back(0);
    }
    /* What followed the last text (another text the game does not read, then the padding). */
    size_t after = r.texts.back().second + 1;
    while (after < r.end && data[after] == 0)
        after++;
    if (after < r.end)
        out.insert(out.end(), data.begin() + static_cast<long>(after), data.begin() + static_cast<long>(r.end));
    out.resize(align(out.size(), 4), 0);
    zgc::write_le(out.data(), 4, static_cast<uint32_t>(out.size() - 4));
    return out;
}

/* The fields of the mail records the mail list reads (UmnMailHeaderCreate), from the record's start. */
std::vector<DataField> mail_fields() {
    std::vector<DataField> f;
    auto add = [&](const char *name, uint32_t offset, FieldType type) {
        DataField d = {};
        d.name = name;
        d.offset = offset;
        d.type = type;
        f.push_back(d);
    };
    add("reply_1", 0x10, FieldType::U8);
    add("reply_2", 0x11, FieldType::U8);
    add("reply_3", 0x12, FieldType::U8);
    add("attachment", 0x13, FieldType::U8);
    add("scenario_limit", 0x14, FieldType::U16);
    add("plugin", 0x16, FieldType::U8);
    add("cost", 0x18, FieldType::S32);
    return f;
}

std::vector<DataField> keyword_fields() {
    DataField d = {};
    d.name = "flag";
    d.offset = 0x14;
    d.type = FieldType::U16;
    return {d};
}

/* ---- The guide's dialogues: data\umn\eventNN.txt ----
 *
 * Text with tags: <speech>NN opens a speech, <char>NAME names its speaker, <mot>N its motion,
 * <msg> its message up to the next '<', </msg> and </speech> close them; <memo> to </memo> is a
 * comment. In a message, '\' and octal digits give a byte (\37 waits for a button and skips the
 * line breaks after it); every other byte is itself. */

struct Speech {
    std::string number;
    std::string speaker;
    size_t speaker_at = 0, speaker_end = 0;
    size_t msg_at = 0, msg_end = 0; /* the message's source text, up to the '<' */
};

bool starts(const std::vector<uint8_t> &data, size_t at, const char *tag) {
    const size_t n = std::strlen(tag);
    return at + n <= data.size() && std::memcmp(data.data() + at, tag, n) == 0;
}

std::vector<Speech> speeches(const std::vector<uint8_t> &data) {
    std::vector<Speech> list;
    Speech current;
    bool open = false;
    for (size_t at = 0; at < data.size(); at++) {
        if (data[at] != '<')
            continue;
        if (starts(data, at, "<memo>")) {
            size_t end = at;
            while (end < data.size() && !starts(data, end, "</memo>"))
                end++;
            at = end;
        } else if (starts(data, at, "<speech>")) {
            current = Speech();
            size_t n = at + 8;
            while (n < data.size() && data[n] >= '0' && data[n] <= '9')
                current.number += static_cast<char>(data[n++]);
            open = true;
        } else if (open && starts(data, at, "<char>")) {
            size_t n = at + 6;
            current.speaker_at = n;
            while (n < data.size() && data[n] >= 'A' && data[n] <= 'Z')
                n++;
            current.speaker_end = n;
            current.speaker = bytes_of(data, current.speaker_at, n);
        } else if (open && starts(data, at, "<msg>")) {
            size_t n = at + 5;
            while (n < data.size() && data[n] == '\n')
                n++;
            current.msg_at = n;
            while (n < data.size() && data[n] != '<')
                n++;
            current.msg_end = n;
            at = n - 1;
        } else if (open && starts(data, at, "</speech>")) {
            list.push_back(current);
            open = false;
        }
    }
    return list;
}

/* The bytes a message's source gives, as the game reads it. */
std::string message_bytes(const std::vector<uint8_t> &data, size_t at, size_t end) {
    std::string out;
    while (at < end) {
        if (data[at] != '\\') {
            out += static_cast<char>(data[at++]);
            continue;
        }
        at++;
        unsigned value = 0;
        while (at < end && data[at] >= '0' && data[at] <= '7')
            value = value * 8 + (data[at++] - '0');
        out += static_cast<char>(value & 0xFF);
        if ((value & 0xFF) == 0x1F)
            while (at < end && data[at] == '\n')
                at++;
    }
    return out;
}

/* The source of a message's bytes: a byte below 0x20 other than a line break, '\' and '<' as an
 * octal escape, a line break after each wait for a button. Because the game's octal reader
 * consumes every following '0'..'7' digit (and skips every '\n' after 0x1F), any such following
 * byte is escaped too so the source parses back to the exact bytes. */
std::string message_source(const std::string &bytes) {
    std::string out;
    bool after_octal = false;
    bool after_waitkey = false;
    for (unsigned char c : bytes) {
        const bool needs_escape = (c < 0x20 && c != '\n') || c == '\\' || c == '<' ||
                                  (after_octal && c >= '0' && c <= '7') || (after_waitkey && c == '\n');
        if (needs_escape) {
            char escape[8];
            std::snprintf(escape, sizeof(escape), "\\%03o", c);
            out += escape;
            if (c == 0x1F) {
                out += '\n';
                after_octal = false;
                after_waitkey = true;
            } else {
                after_octal = true;
                after_waitkey = false;
            }
        } else {
            out += static_cast<char>(c);
            after_octal = false;
            after_waitkey = false;
        }
    }
    return out;
}

std::string event_path(int number) {
    char path[32];
    std::snprintf(path, sizeof(path), "data\\umn\\event%02d.txt", number);
    return path;
}

const char *const kSpeakers[] = {"UKUN", "SHION"};

/* The id of the speech at index k of an event: its place in the file from 1 (the speeches' own
 * numbers repeat in some files). */
std::string speech_id(const char *event, size_t k) {
    char id[16];
    std::snprintf(id, sizeof(id), "%s:%02zu", event, k + 1);
    return id;
}

/* ---- The record tables of the terminal ---- */

struct Plugins {
    size_t record = 0, name = 0; /* 0x80 and 0x20, or the Japanese release's 0x7f and 0x21 */
};

bool plugin_layout(const std::vector<uint8_t> &data, Plugins &p) {
    if (data.size() >= 6 * 0x80) {
        p.record = 0x80;
        p.name = 0x20;
    } else if (data.size() >= 6 * 0x7F) {
        p.record = 0x7F;
        p.name = 0x21;
    } else {
        return false;
    }
    return true;
}

} // namespace

void terminal_tables(ZfsSystem *files, std::vector<zgc::DataTable> &tables) {
    std::vector<uint8_t> data;
    /* The pages. */
    {
        zgc::DataTable t;
        t.name = "terminal/pages.csv";
        t.columns = {"id", "text"};
        for (int n = 0; n < 10000; n++) {
            std::string text;
            if (!read_game_file(files, page_path(n), data) || !page_text(data, text))
                continue;
            t.source += (t.source.empty() ? "" : ";") + page_path(n);
            char id[8];
            std::snprintf(id, sizeof(id), "%04d", n);
            t.rows.push_back({id, readable(text)});
        }
        if (!t.rows.empty())
            tables.push_back(std::move(t));
    }
    /* The mails' list. */
    if (read_game_file(files, kHeaderList, data)) {
        zgc::DataTable t;
        t.name = "terminal/mails.csv";
        t.source = kHeaderList;
        const std::vector<DataField> fields = mail_fields();
        t.columns = zgc::layout_columns(fields);
        t.columns.push_back("subject");
        t.columns.push_back("sender");
        for (const ListRecord &r : list_records(data, 2)) {
            std::vector<std::string> row = {std::to_string(r.id)};
            for (const DataField &f : fields)
                row.push_back(zgc::format_field(f, data.data() + r.start, nullptr));
            for (const auto &text : r.texts)
                row.push_back(readable(bytes_of(data, text.first, text.second)));
            t.rows.push_back(std::move(row));
        }
        tables.push_back(std::move(t));
    }
    /* The keywords of the database. */
    if (read_game_file(files, kDbHeader, data)) {
        zgc::DataTable t;
        t.name = "terminal/keywords.csv";
        t.source = kDbHeader;
        const std::vector<DataField> fields = keyword_fields();
        t.columns = {"id", "flag", "title"};
        for (const ListRecord &r : list_records(data, 1))
            t.rows.push_back({std::to_string(r.id), zgc::format_field(fields[0], data.data() + r.start, nullptr),
                              readable(bytes_of(data, r.texts[0].first, r.texts[0].second))});
        tables.push_back(std::move(t));
    }
    /* The plug-ins: six records of a name and a description. */
    Plugins p;
    if (read_game_file(files, kPluginText, data) && plugin_layout(data, p)) {
        zgc::DataTable t;
        t.name = "terminal/plugins.csv";
        t.source = kPluginText;
        t.columns = {"id", "name", "description"};
        for (int i = 0; i < 6; i++) {
            const size_t at = static_cast<size_t>(i) * p.record;
            t.rows.push_back({std::to_string(i), readable(bytes_of(data, at, text_end(data, at, at + p.name))),
                              readable(bytes_of(data, at + p.name, text_end(data, at + p.name, at + p.record)))});
        }
        tables.push_back(std::move(t));
    }
    /* The mails each mail leads to, with the subjects of the mail list beside their numbers. */
    std::map<long, std::string> subjects;
    if (read_game_file(files, kHeaderList, data))
        for (const ListRecord &r : list_records(data, 2)) {
            std::string subject = readable(bytes_of(data, r.texts[0].first, r.texts[0].second));
            const size_t label = subject.find('}');
            if (subject.rfind("Subject: ", 0) == 0)
                subject = subject.substr(label != std::string::npos ? label + 1 : 9);
            subjects[r.id] = subject;
        }
    if (read_game_file(files, kHistoryTree, data)) {
        zgc::DataTable t;
        t.name = "terminal/mail-tree.csv";
        t.source = kHistoryTree;
        t.columns = {"id", "[subject]", "next_1", "next_2", "next_3", "next_4"};
        auto mail = [&](long id) {
            auto found = subjects.find(id);
            return std::to_string(id) + (id != 255 && found != subjects.end() ? " (" + found->second + ")" : "");
        };
        for (size_t i = 0; i + 4 <= data.size(); i += 4) {
            auto own = subjects.find(static_cast<long>(i / 4));
            t.rows.push_back({std::to_string(i / 4), own == subjects.end() ? std::string() : own->second, mail(data[i]),
                              mail(data[i + 1]), mail(data[i + 2]), mail(data[i + 3])});
        }
        tables.push_back(std::move(t));
    }
    /* The guide's dialogues. */
    {
        zgc::DataTable t;
        t.name = "terminal/guide.csv";
        t.columns = {"id", "speaker", "text"};
        for (int n = 0; n < 100; n++) {
            if (!read_game_file(files, event_path(n), data))
                continue;
            t.source += (t.source.empty() ? "" : ";") + event_path(n);
            char event[8];
            std::snprintf(event, sizeof(event), "%02d", n);
            const std::vector<Speech> list = speeches(data);
            for (size_t k = 0; k < list.size(); k++)
                t.rows.push_back({speech_id(event, k), list[k].speaker,
                                  readable(message_bytes(data, list[k].msg_at, list[k].msg_end))});
        }
        if (!t.rows.empty())
            tables.push_back(std::move(t));
    }
}

void terminal_import(ZfsSystem *files, std::map<std::string, std::vector<zgc::CellEdit>> &cells,
                     const std::function<void(const std::string &key, const std::vector<uint8_t> &data)> &file,
                     const std::function<void(int index, const std::string &text)> &refuse) {
    std::vector<uint8_t> data;
    auto take = [&](const char *table) {
        auto found = cells.find(table);
        std::vector<zgc::CellEdit> list;
        if (found != cells.end()) {
            list = std::move(found->second);
            cells.erase(found);
        }
        return list;
    };
    /* Pages. */
    {
        std::map<std::string, std::vector<zgc::CellEdit>> by_page;
        for (zgc::CellEdit &c : take("terminal/pages.csv"))
            by_page[c.id].push_back(c);
        for (const auto &page : by_page) {
            const int number = std::atoi(page.first.c_str());
            std::string text;
            const bool known = page.first.size() == 4 &&
                               page.first.find_first_not_of("0123456789") == std::string::npos &&
                               read_game_file(files, page_path(number), data) && page_text(data, text);
            bool changed = false;
            for (const zgc::CellEdit &c : page.second) {
                std::string bytes, why;
                if (!known) {
                    refuse(c.index, "the table has no row " + c.id);
                } else if (c.column != "text") {
                    refuse(c.index, "the table has no column " + c.column);
                } else if (readable(text) == c.value) {
                } else if (!game_bytes(c.value, bytes, why) || !set_page_text(data, bytes, why)) {
                    refuse(c.index, why);
                } else {
                    text = bytes;
                    changed = true;
                }
            }
            if (changed)
                file(page_path(number), data);
        }
    }
    /* The two lists. */
    struct List {
        const char *table, *path;
        int texts;
        std::vector<DataField> fields;
        std::vector<std::string> text_columns;
    };
    const List lists[] = {{"terminal/mails.csv", kHeaderList, 2, mail_fields(), {"subject", "sender"}},
                          {"terminal/keywords.csv", kDbHeader, 1, keyword_fields(), {"title"}}};
    for (const List &l : lists) {
        std::vector<zgc::CellEdit> edits = take(l.table);
        if (edits.empty())
            continue;
        if (!read_game_file(files, l.path, data)) {
            for (const zgc::CellEdit &c : edits)
                refuse(c.index, std::string("the game has no file ") + l.path);
            continue;
        }
        const std::vector<ListRecord> records = list_records(data, l.texts);
        std::vector<std::vector<std::string>> texts(records.size());
        std::vector<bool> retext(records.size(), false);
        bool changed = false;
        for (size_t r = 0; r < records.size(); r++)
            for (const auto &t : records[r].texts)
                texts[r].push_back(bytes_of(data, t.first, t.second));
        for (const zgc::CellEdit &c : edits) {
            size_t r = 0;
            while (r < records.size() && std::to_string(records[r].id) != c.id)
                r++;
            if (r == records.size()) {
                refuse(c.index, "the table has no row " + c.id);
                continue;
            }
            const auto text = std::find(l.text_columns.begin(), l.text_columns.end(), c.column);
            if (text != l.text_columns.end()) {
                const size_t k = static_cast<size_t>(text - l.text_columns.begin());
                std::string bytes, why;
                if (readable(texts[r][k]) == c.value)
                    continue;
                if (!game_bytes(c.value, bytes, why)) {
                    refuse(c.index, why);
                    continue;
                }
                texts[r][k] = bytes;
                retext[r] = true;
                continue;
            }
            const DataField *field = nullptr;
            for (const DataField &f : l.fields)
                if (c.column == f.name)
                    field = &f;
            std::string why;
            if (!field) {
                refuse(c.index, "the table has no column " + c.column);
            } else if (zgc::format_field(*field, data.data() + records[r].start, nullptr) != c.value) {
                if (zgc::parse_field(*field, c.value, data.data() + records[r].start, nullptr, why))
                    changed = true;
                else
                    refuse(c.index, why);
            }
        }
        std::vector<uint8_t> out;
        size_t done = 0;
        for (size_t r = 0; r < records.size(); r++) {
            if (!retext[r])
                continue;
            out.insert(out.end(), data.begin() + static_cast<long>(done),
                       data.begin() + static_cast<long>(records[r].start));
            const std::vector<uint8_t> record = rebuilt_record(data, records[r], texts[r]);
            out.insert(out.end(), record.begin(), record.end());
            done = records[r].end;
            changed = true;
        }
        out.insert(out.end(), data.begin() + static_cast<long>(done), data.end());
        if (changed)
            file(l.path, out);
    }
    /* The plug-ins. */
    {
        std::vector<zgc::CellEdit> edits = take("terminal/plugins.csv");
        Plugins p;
        if (!edits.empty() && read_game_file(files, kPluginText, data) && plugin_layout(data, p)) {
            bool changed = false;
            for (const zgc::CellEdit &c : edits) {
                const int i = c.id.size() == 1 && c.id[0] >= '0' && c.id[0] <= '5' ? c.id[0] - '0' : -1;
                const bool name = c.column == "name";
                if (i < 0) {
                    refuse(c.index, "the table has no row " + c.id);
                    continue;
                }
                if (!name && c.column != "description") {
                    refuse(c.index, "the table has no column " + c.column);
                    continue;
                }
                const size_t at = static_cast<size_t>(i) * p.record + (name ? 0 : p.name);
                const size_t room = name ? p.name : p.record - p.name;
                if (readable(bytes_of(data, at, text_end(data, at, at + room))) == c.value)
                    continue;
                std::string bytes, why;
                if (!game_bytes(c.value, bytes, why)) {
                    refuse(c.index, why);
                    continue;
                }
                if (bytes.size() + 1 > room) {
                    refuse(c.index, "the text takes " + std::to_string(bytes.size()) + " bytes, the field holds " +
                                        std::to_string(room - 1));
                    continue;
                }
                std::memcpy(data.data() + at, bytes.data(), bytes.size());
                std::memset(data.data() + at + bytes.size(), 0, room - bytes.size());
                changed = true;
            }
            if (changed)
                file(kPluginText, data);
        } else {
            for (const zgc::CellEdit &c : edits)
                refuse(c.index, std::string("the game has no file ") + kPluginText);
        }
    }
    /* The mail tree. */
    {
        std::vector<zgc::CellEdit> edits = take("terminal/mail-tree.csv");
        if (!edits.empty() && read_game_file(files, kHistoryTree, data)) {
            bool changed = false;
            for (const zgc::CellEdit &c : edits) {
                const long row = c.id.find_first_not_of("0123456789") == std::string::npos && !c.id.empty()
                                     ? std::atol(c.id.c_str())
                                     : -1;
                const int slot =
                    c.column.size() == 6 && c.column.rfind("next_", 0) == 0 && c.column[5] >= '1' && c.column[5] <= '4'
                        ? c.column[5] - '1'
                        : -1;
                char *end = nullptr;
                const std::string cell = zgc::reference_value(c.value);
                const long value = std::strtol(cell.c_str(), &end, 10);
                if (row < 0 || static_cast<size_t>(row) * 4 + 4 > data.size())
                    refuse(c.index, "the table has no row " + c.id);
                else if (slot < 0)
                    refuse(c.index, "the table has no column " + c.column);
                else if (cell.empty() || *end != 0 || value < 0 || value > 255)
                    refuse(c.index, "the value " + c.value + " is outside 0 to 255 (255: no mail)");
                else if (data[static_cast<size_t>(row) * 4 + static_cast<size_t>(slot)] != value) {
                    data[static_cast<size_t>(row) * 4 + static_cast<size_t>(slot)] = static_cast<uint8_t>(value);
                    changed = true;
                }
            }
            if (changed)
                file(kHistoryTree, data);
        } else {
            for (const zgc::CellEdit &c : edits)
                refuse(c.index, std::string("the game has no file ") + kHistoryTree);
        }
    }
    /* The guide's dialogues. */
    {
        std::map<int, std::vector<zgc::CellEdit>> by_event;
        for (zgc::CellEdit &c : take("terminal/guide.csv")) {
            const size_t colon = c.id.find(':');
            by_event[colon == 2 ? std::atoi(c.id.substr(0, 2).c_str()) : -1].push_back(c);
        }
        for (const auto &event : by_event) {
            if (event.first < 0 || !read_game_file(files, event_path(event.first), data)) {
                for (const zgc::CellEdit &c : event.second)
                    refuse(c.index, "the table has no row " + c.id);
                continue;
            }
            const std::vector<Speech> list = speeches(data);
            /* The replacements, applied from the end of the file so that earlier places stay. */
            std::map<size_t, std::pair<size_t, std::string>> replace;
            char name[4];
            std::snprintf(name, sizeof(name), "%02d", event.first);
            for (const zgc::CellEdit &c : event.second) {
                const Speech *s = nullptr;
                for (size_t k = 0; k < list.size(); k++)
                    if (c.id == speech_id(name, k))
                        s = &list[k];
                if (!s) {
                    refuse(c.index, "the table has no row " + c.id);
                } else if (c.column == "speaker") {
                    if (c.value == s->speaker)
                        continue;
                    if (std::find(std::begin(kSpeakers), std::end(kSpeakers), c.value) == std::end(kSpeakers))
                        refuse(c.index, "the speaker is UKUN or SHION");
                    else
                        replace[s->speaker_at] = {s->speaker_end, c.value};
                } else if (c.column == "text") {
                    if (readable(message_bytes(data, s->msg_at, s->msg_end)) == c.value)
                        continue;
                    std::string bytes, why;
                    if (!game_bytes(c.value, bytes, why)) {
                        refuse(c.index, why);
                        continue;
                    }
                    replace[s->msg_at] = {s->msg_end, message_source(bytes)};
                } else {
                    refuse(c.index, "the table has no column " + c.column);
                }
            }
            if (replace.empty())
                continue;
            for (auto it = replace.rbegin(); it != replace.rend(); ++it) {
                data.erase(data.begin() + static_cast<long>(it->first),
                           data.begin() + static_cast<long>(it->second.first));
                data.insert(data.begin() + static_cast<long>(it->first), it->second.second.begin(),
                            it->second.second.end());
            }
            file(event_path(event.first), data);
        }
    }
}

} // namespace x1
