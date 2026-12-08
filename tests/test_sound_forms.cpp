/* The editable forms of sound of all three games (x1_sound_forms.h, x2_sound_forms.h,
 * x3_sound_forms.h, engine/zgc_sound.h):
 *
 *   - the codecs alone: WAV files with their loop, the 4-bit ADPCM of the sound chip and ADX frames
 *     encoded and decoded back near the input, the loop rules of a bank's sample;
 *   - on the user's converted data, every sound file and member of the games: its forms exported and
 *     imported back unedited give its bytes back byte for byte, and the table of the rooms of
 *     Episode I's wave banks is the largest bank of the game at each address;
 *   - edits: a sample of a bank and a stream replaced by a tone come back as that tone, the others
 *     unchanged, a sample at another rate changes the pitch it is played at (or is refused where the
 *     tones ignore the record's rate), and what a format cannot hold is refused with the name of the
 *     form; a mod with such a form gets the rebuilt file in its generated layer.
 *
 *   test_sound_forms <output folder>
 *
 * The data is read where a scan of every file of the games found sound: Episode I's data\sound\,
 * data\yamamoto\snd\, data\yajima\ and the members of the scene archives, Episode II's .vsf and
 * .adx files of every pack, Episode III's .dap, .dat and .adx files of every pack. The mods of the
 * edits stay below the output folder (x1-tone, x2-tone, x3-tone), for runs of the games. A game
 * whose packs are absent is skipped; with none, after the codec checks, the test exits with 77. */
#include "x1_convert.h"
#include "x1_sound_forms.h"
#include "x2_convert.h"
#include "x2_sound_forms.h"
#include "x3_convert.h"
#include "x3_sound_forms.h"

#include "engine/zgc_sound.h"
#include "ztest.h"
#include "zohar/zfs.h"
#include "zohar/zgame.h"
#include "zohar/zlog.h"
#include "zohar/zmod.h"
#include "zohar/zv.h"

#include <algorithm>
#include <cmath>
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
#ifndef ZOHAR_X3_DATA_DIR
#define ZOHAR_X3_DATA_DIR "out/x3"
#endif

extern "C" const ZGameModding x3_game_modding;

namespace fs = std::filesystem;

namespace {

using Forms = std::map<std::string, std::vector<uint8_t>>;

const double kPi = 3.14159265358979323846;

std::vector<int16_t> tone(size_t frames, int channels, double frequency, uint32_t rate, double level = 12000.0) {
    std::vector<int16_t> out(frames * static_cast<size_t>(channels));
    for (size_t i = 0; i < frames; i++)
        for (int c = 0; c < channels; c++)
            out[i * static_cast<size_t>(channels) + static_cast<size_t>(c)] =
                static_cast<int16_t>(std::lrint(level * std::sin(2.0 * kPi * frequency * i / rate)));
    return out;
}

/* The ratio of the signal to the difference, in decibels. */
double snr(const std::vector<int16_t> &want, const std::vector<int16_t> &got, size_t skip = 0) {
    double signal = 0, noise = 0;
    for (size_t i = skip; i < want.size() && i < got.size(); i++) {
        signal += static_cast<double>(want[i]) * want[i];
        const double d = static_cast<double>(want[i]) - got[i];
        noise += d * d;
    }
    return noise == 0 ? 200.0 : 10.0 * std::log10(signal / noise);
}

bool contains(const std::string &text, const char *part) {
    return text.find(part) != std::string::npos;
}

std::vector<uint8_t> wav_of(const zgc::Sound &sound) {
    std::vector<uint8_t> out;
    zgc::wav_write(sound, out);
    return out;
}

zgc::Sound sound_of(const std::vector<uint8_t> &wav) {
    zgc::Sound sound;
    std::string error;
    ZTEST_CHECK(zgc::wav_read(wav.data(), wav.size(), sound, error));
    return sound;
}

/* ---- The codecs ---- */

void codec_checks() {
    /* WAV with a loop, and a float file of 16-bit values read back exactly. */
    zgc::Sound sound;
    sound.rate = 22050;
    sound.channels = 2;
    sound.samples = tone(1000, 2, 440.0, 22050);
    sound.looped = true;
    sound.loop_start = 100;
    sound.loop_end = 900;
    const zgc::Sound back = sound_of(wav_of(sound));
    ZTEST_CHECK(back.samples == sound.samples && back.rate == 22050 && back.channels == 2 && back.has_loop_chunk &&
                back.looped && back.loop_start == 100 && back.loop_end == 900);
    std::vector<uint8_t> wav = wav_of(sound);
    std::vector<uint8_t> as_float(wav.begin(), wav.begin() + 44);
    as_float[20] = 3;  /* float */
    as_float[34] = 32; /* bits */
    for (int16_t s : sound.samples) {
        const float f = static_cast<float>(s / 32768.0);
        uint8_t b[4];
        std::memcpy(b, &f, 4);
        as_float.insert(as_float.end(), b, b + 4);
    }
    const uint32_t data_bytes = static_cast<uint32_t>(sound.samples.size() * 4);
    std::memcpy(as_float.data() + 40, &data_bytes, 4);
    const zgc::Sound from_float = sound_of(as_float);
    ZTEST_CHECK(from_float.samples == sound.samples && !from_float.has_loop_chunk);

    /* A bank's sample: a tone encoded and decoded, one-shot and looped. */
    zgc::Sound mono;
    mono.rate = 22050;
    mono.channels = 1;
    mono.samples = tone(2800, 1, 1000.0, 22050);
    zgc::AdpcmSample none, sample;
    std::string error;
    ZTEST_CHECK(zgc::adpcm_sample_encode(none, {}, mono, sample, error));
    std::vector<int16_t> pcm;
    zgc::adpcm_sample_decode(sample, pcm);
    const double adpcm_snr = snr(mono.samples, pcm);
    std::printf("ADPCM: a tone comes back at %.1f dB\n", adpcm_snr);
    ZTEST_CHECK(adpcm_snr > 25.0);
    ZTEST_CHECK(!sample.looped && sample.blocks.size() == 100 * 16 && (sample.blocks.back() & 0) == 0 &&
                sample.blocks[99 * 16 + 1] == zgc::kAdpcmEnd);
    /* The same sound with the decoded samples of its first encoding keeps every block. */
    zgc::Sound again = mono;
    again.samples = pcm;
    zgc::AdpcmSample kept;
    ZTEST_CHECK(zgc::adpcm_sample_encode(sample, pcm, again, kept, error) && kept.blocks == sample.blocks);
    ZTEST_CHECK(zgc::adpcm_sample_same(sample, pcm, again));
    mono.has_loop_chunk = true;
    mono.looped = true;
    mono.loop_start = 290; /* moved to 308 by 18 samples of silence */
    mono.loop_end = 2530;
    ZTEST_CHECK(zgc::adpcm_sample_encode(none, {}, mono, sample, error));
    ZTEST_CHECK(sample.looped && sample.loop_block == 11 && sample.blocks.size() == 91 * 16);
    ZTEST_CHECK(sample.blocks[11 * 16 + 1] == zgc::kAdpcmLoopStart &&
                sample.blocks[90 * 16 + 1] == (zgc::kAdpcmEnd | zgc::kAdpcmRepeat));
    mono.loop_end = 2531;
    ZTEST_CHECK(!zgc::adpcm_sample_encode(none, {}, mono, sample, error) && contains(error, "multiple of 28"));

    /* ADX frames of a stereo tone. */
    int16_t coefficient[2];
    zgc::adx_coefficients(500, 48000, coefficient);
    const std::vector<int16_t> stereo = tone(32 * 200, 1, 600.0, 48000);
    int16_t history[2] = {0, 0}, decode_history[2] = {0, 0};
    std::vector<int16_t> decoded(stereo.size());
    for (size_t f = 0; f < 200; f++) {
        uint8_t frame[18];
        zgc::adx_encode_frame(stereo.data() + f * 32, coefficient, history, frame);
        zgc::adx_decode_frame(frame, coefficient, decode_history, decoded.data() + f * 32);
        ZTEST_CHECK(history[0] == decode_history[0] && history[1] == decode_history[1]);
    }
    const double adx_snr = snr(stereo, decoded);
    std::printf("ADX: a tone comes back at %.1f dB\n", adx_snr);
    ZTEST_CHECK(adx_snr > 25.0);

    /* Twice the rate and back. */
    zgc::Sound up, down;
    zgc::resample(back, 44100, up);
    zgc::resample(up, 22050, down);
    ZTEST_CHECK(up.frames() == 2000 && up.loop_start == 200 && up.loop_end == 1800 && down.frames() == 1000);
    ZTEST_CHECK(snr(back.samples, down.samples) > 30.0);
}

/* ---- The data ---- */

void collect(void *user, const char *name, const void *data, size_t size) {
    const uint8_t *p = static_cast<const uint8_t *>(data);
    (*static_cast<Forms *>(user))[name].assign(p, p + size);
}

void take(void *user, const void *data, size_t size) {
    const uint8_t *p = static_cast<const uint8_t *>(data);
    static_cast<std::vector<uint8_t> *>(user)->assign(p, p + size);
}

int export_forms(const ZGameModding &m, ZfsSystem *files, const std::string &path, const std::vector<uint8_t> &data,
                 Forms &forms) {
    char error[512] = "";
    forms.clear();
    const int n = m.export_forms(files, path.c_str(), data.data(), data.size(), collect, &forms, error, sizeof(error));
    if (n < 0)
        std::printf("  export of %s: %s\n", path.c_str(), error);
    return n;
}

int import_forms(const ZGameModding &m, const std::string &path, const std::vector<uint8_t> &data, const Forms &forms,
                 std::vector<uint8_t> &out, std::string &error) {
    std::vector<ZGameFormFile> list;
    for (const auto &f : forms)
        list.push_back({f.first.c_str(), f.second.data(), f.second.size()});
    char text[512] = "";
    out.clear();
    const int r = m.import_forms(nullptr, path.c_str(), data.data(), data.size(), list.data(),
                                 static_cast<int>(list.size()), take, nullptr, &out, text, sizeof(text));
    error = text;
    return r;
}

struct Totals {
    uint64_t paths = 0, forms = 0, wavs = 0, bytes = 0, identical = 0, index_only = 0;
    std::vector<std::string> failed;
};

/* The forms of one path out and back. */
void round_trip(const ZGameModding &m, ZfsSystem *files, const std::string &path, const std::vector<uint8_t> &data,
                Totals &totals) {
    Forms forms;
    const int n = export_forms(m, files, path, data, forms);
    if (n == 0)
        return;
    /* A model's forms are checked by test_model_forms, a movie's by test_movie_forms. */
    if (n > 0 && std::any_of(forms.begin(), forms.end(), [](const auto &f) {
            return (f.first.rfind("model", 0) == 0 && contains(f.first, ".gltf")) || f.first == ZV_MOVIE_FORM;
        }))
        return;
    totals.paths++;
    if (n < 0) {
        totals.failed.push_back(path + " (export)");
        return;
    }
    totals.forms += forms.size();
    for (const auto &f : forms)
        totals.wavs += contains(f.first, ".wav") ? 1 : 0;
    totals.bytes += data.size();
    std::vector<uint8_t> back;
    std::string error;
    const int r = import_forms(m, path, data, forms, back, error);
    const bool sound = std::any_of(forms.begin(), forms.end(), [](const auto &f) { return contains(f.first, ".wav"); });
    if (!sound) /* a bank of placeholders only: its index and nothing to import */
        totals.index_only += r == Z_ERROR_UNSUPPORTED ? 1 : 0;
    if (!sound && r == Z_ERROR_UNSUPPORTED)
        totals.identical++;
    else if (r == Z_OK && back == data)
        totals.identical++;
    else
        totals.failed.push_back(path + " (import " + std::to_string(r) + ": " + error + ")");
}

void report(const char *what, const Totals &t) {
    std::printf("%s: %llu files with sound forms, %llu forms (%llu WAV files), %.1f MB, %llu imported back byte for "
                "byte (%llu of them banks of placeholders, with an index alone)\n",
                what, static_cast<unsigned long long>(t.paths), static_cast<unsigned long long>(t.forms),
                static_cast<unsigned long long>(t.wavs), t.bytes / 1e6, static_cast<unsigned long long>(t.identical),
                static_cast<unsigned long long>(t.index_only));
    for (size_t k = 0; k < t.failed.size() && k < 20; k++)
        std::printf("  failed: %s\n", t.failed[k].c_str());
    ZTEST_CHECK(t.paths > 0);
    ZTEST_CHECK_EQ(t.failed.size(), 0);
}

bool read_entry(const ZpkPack *pack, uint64_t index, std::vector<uint8_t> &data) {
    ZpkEntryInfo info;
    if (zpk_entry_info(pack, index, &info) != Z_OK)
        return false;
    data.resize(static_cast<size_t>(info.size));
    return zpk_read(pack, index, 0, data.data(), data.size()) == Z_OK;
}

bool read_key(const ZpkPack *pack, const std::string &key, std::vector<uint8_t> &data) {
    const int64_t index = zpk_find(pack, key.c_str(), 0xFFFFFFFFu);
    return index >= 0 && read_entry(pack, static_cast<uint64_t>(index), data);
}

std::string lower(std::string text) {
    for (char &c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

bool ends(const std::string &text, const char *suffix) {
    const size_t n = std::strlen(suffix);
    return text.size() >= n && text.compare(text.size() - n, n, suffix) == 0;
}

void write_file(const fs::path &path, const std::vector<uint8_t> &data) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary)
        .write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
}

/* The place of a key ('/' or '\\' between its parts) in a mod folder (zmod.h): sounds/<path>/<name>. */
fs::path mod_path(const fs::path &mod, const std::string &key) {
    std::string path = key;
    std::replace(path.begin(), path.end(), '/', '\\');
    char place[1024];
    zmod_path_of_key(path.c_str(), ZMOD_KIND_SOUNDS, place, sizeof(place));
    return mod / place;
}

void write_manifest(const fs::path &mod, const char *id, const char *game) {
    const std::string text =
        std::string("id = \"") + id + "\"\nname = \"" + id + "\"\nversion = \"1\"\ngame = \"" + game + "\"\n";
    write_file(mod / "mod.toml", std::vector<uint8_t>(text.begin(), text.end()));
}

/* Builds the generated layer of one mod over a game's packs and reads path from the result. */
bool layer_file(const ZGameModule &module, const std::string &folder, const fs::path &mod, const fs::path &cache,
                const std::vector<std::string> &packs, const std::string &path, std::vector<uint8_t> &out) {
    ZmodList *mods = zmod_list_create();
    zmod_list_add(mods, mod.string().c_str(), module.id);
    const std::string main_pack = folder + "/main.zpk";
    const std::string cache_folder = cache.string();
    ZmodLayerJob job = {};
    job.game = &module;
    job.mods = mods;
    job.main_pack = main_pack.c_str();
    job.cache_folder = cache_folder.c_str();
    const int result = zmod_layer_prepare(&job);
    ZTEST_CHECK_EQ(result, Z_OK);
    if (result != Z_OK)
        std::printf("  layer: %s\n", job.error);
    ZTEST_CHECK(job.needed && job.forms == 1);
    ZfsSystem *files = zfs_create(1);
    for (const std::string &p : packs)
        zfs_mount_pack(files, (folder + "/" + p).c_str(), 0, nullptr);
    zmod_mount(files, mods, zlog_channel("test"));
    if (job.needed)
        zfs_mount_pack(files, job.path, ZMOD_LAYER_PRIORITY, nullptr);
    bool ok = false;
    if (ZfsFile *f = zfs_open(files, path.c_str())) {
        out.resize(static_cast<size_t>(zfs_size(f)));
        ok = zfs_read(f, 0, out.data(), static_cast<int64_t>(out.size())) == Z_OK;
        zfs_close(f);
    }
    zfs_destroy(files);
    zmod_list_destroy(mods);
    return ok;
}

/* The decoded samples of a form. */
std::vector<int16_t> samples_of(const Forms &forms, const std::string &name) {
    auto f = forms.find(name);
    ZTEST_CHECK(f != forms.end());
    return f == forms.end() ? std::vector<int16_t>() : sound_of(f->second).samples;
}

/* ---- Episode I ---- */

bool x1_sound_path(const std::string &key) {
    const std::string l = lower(key);
    return l.rfind("data\\sound\\", 0) == 0 || l.rfind("data\\yamamoto\\snd\\", 0) == 0 ||
           (l.rfind("data\\yajima\\", 0) == 0 && ends(l, ".vds"));
}

void x1_data(const std::string &folder, const fs::path &out) {
    const ZGameModding &m = x1_game_modding;
    int error = 0;
    ZpkPack *pack = zpk_open((folder + "/main.zpk").c_str(), &error);
    ZTEST_CHECK(pack != nullptr);
    if (!pack)
        return;
    Totals files, members;
    std::map<uint32_t, uint32_t> rooms;
    std::vector<uint8_t> data;
    for (uint64_t i = 0, n = zpk_entry_count(pack); i < n; i++) {
        ZpkEntryInfo info;
        if (zpk_entry_info(pack, i, &info) != Z_OK)
            continue;
        const std::string key = info.key;
        const bool archive = lower(key).rfind("data\\scene\\", 0) == 0 && ends(lower(key), ".a");
        if ((!x1_sound_path(key) && !archive) || !read_entry(pack, i, data))
            continue;
        if (!archive) {
            for (const x1::SoundBankUse &b : x1::sound_banks_of(key, data.data(), data.size()))
                rooms[b.address] = std::max(rooms[b.address], b.bytes);
            round_trip(m, nullptr, key, data, files);
            continue;
        }
        std::vector<std::vector<uint8_t>> list;
        char why[256] = "";
        auto add = [](void *user, int index, const void *bytes, size_t size) {
            auto &l = *static_cast<std::vector<std::vector<uint8_t>> *>(user);
            l.resize(std::max(l.size(), static_cast<size_t>(index) + 1));
            l[static_cast<size_t>(index)].assign(static_cast<const uint8_t *>(bytes),
                                                 static_cast<const uint8_t *>(bytes) + size);
        };
        if (m.split(key.c_str(), data.data(), data.size(), add, &list, why, sizeof(why)) < 0)
            continue;
        for (size_t k = 0; k < list.size(); k++) {
            const std::string member = key + "#" + std::to_string(k);
            for (const x1::SoundBankUse &b : x1::sound_banks_of(member, list[k].data(), list[k].size()))
                rooms[b.address] = std::max(rooms[b.address], b.bytes);
            round_trip(m, nullptr, member, list[k], members);
        }
    }
    report("x1 files", files);
    report("x1 members of the scene archives", members);
    for (const auto &r : rooms) {
        const bool same = x1::sound_bank_room(r.first) == r.second;
        ZTEST_CHECK(same);
        if (!same)
            std::printf("  room of the banks at 0x%X: %u in the table, %u in the data\n", r.first,
                        x1::sound_bank_room(r.first), r.second);
    }
    std::printf("x1: %zu addresses of wave banks, every one with its room\n", rooms.size());

    /* A wave bank: sample 00 becomes a tone of its length, sample 01 plays at twice its rate. */
    const std::string bank_path = "data\\sound\\sed\\BOSS004C.SWD";
    std::vector<uint8_t> bank;
    ZTEST_CHECK(read_key(pack, bank_path, bank));
    Forms forms, edited_forms, again;
    ZTEST_CHECK(export_forms(m, nullptr, bank_path, bank, forms) > 2);
    zgc::Sound first = sound_of(forms["00.wav"]), second = sound_of(forms["01.wav"]);
    zgc::Sound tone00 = first;
    tone00.samples = tone(first.frames(), 1, 1000.0, first.rate);
    edited_forms["00.wav"] = wav_of(tone00);
    second.rate *= 2;
    edited_forms["01.wav"] = wav_of(second);
    std::vector<uint8_t> rebuilt;
    std::string why;
    ZTEST_CHECK_EQ(import_forms(m, bank_path, bank, edited_forms, rebuilt, why), Z_OK);
    ZTEST_CHECK(rebuilt != bank &&
                export_forms(m, nullptr, bank_path, rebuilt, again) == static_cast<int>(forms.size()));
    const double bank_snr = snr(tone00.samples, samples_of(again, "00.wav"));
    std::printf("x1 %s: the tone of sample 00 comes back at %.1f dB\n", bank_path.c_str(), bank_snr);
    ZTEST_CHECK(bank_snr > 20.0);
    ZTEST_CHECK(sound_of(again["01.wav"]).rate == second.rate);
    ZTEST_CHECK(samples_of(again, "01.wav") == second.samples);
    for (const auto &f : forms)
        if (f.first != "00.wav" && f.first != "01.wav" && f.first != "index.txt")
            ZTEST_CHECK(again[f.first] == f.second);
    /* What a bank cannot take. */
    zgc::Sound stereo = first;
    stereo.channels = 2;
    stereo.samples = tone(first.frames(), 2, 500.0, first.rate);
    ZTEST_CHECK_EQ(import_forms(m, bank_path, bank, {{"00.wav", wav_of(stereo)}}, rebuilt, why), Z_ERROR_FORMAT);
    ZTEST_CHECK(contains(why, "sounds/data/sound/sed/BOSS004C.SWD/00.wav") && contains(why, "mono"));
    zgc::Sound longer = first;
    longer.samples = tone(first.frames() * 40, 1, 500.0, first.rate);
    ZTEST_CHECK(import_forms(m, bank_path, bank, {{"00.wav", wav_of(longer)}}, rebuilt, why) != Z_OK);
    ZTEST_CHECK(contains(why, "BOSS004C.SWD") && contains(why, "more than"));
    std::printf("x1: refused as it should: %s\n", why.c_str());

    /* A battle sound container: sample 00 of its third wave bank becomes a tone. */
    const std::string container_path = "data\\yamamoto\\snd\\sed\\mons005.bin";
    std::vector<uint8_t> container, container_rebuilt;
    ZTEST_CHECK(read_key(pack, container_path, container));
    Forms container_forms, container_again;
    ZTEST_CHECK(export_forms(m, nullptr, container_path, container, container_forms) > 4);
    zgc::Sound unit = sound_of(container_forms["bank2/00.wav"]);
    zgc::Sound unit_tone = unit;
    unit_tone.samples = tone(unit.frames() + 5000, 1, 700.0, unit.rate);
    ZTEST_CHECK_EQ(
        import_forms(m, container_path, container, {{"bank2/00.wav", wav_of(unit_tone)}}, container_rebuilt, why),
        Z_OK);
    ZTEST_CHECK(container_rebuilt.size() > container.size());
    ZTEST_CHECK(container_rebuilt.size() >= 8 && container_rebuilt[4] == (container_rebuilt.size() & 0xFF) &&
                container_rebuilt[5] == ((container_rebuilt.size() >> 8) & 0xFF));
    ZTEST_CHECK(export_forms(m, nullptr, container_path, container_rebuilt, container_again) ==
                static_cast<int>(container_forms.size()));
    std::vector<int16_t> unit_back = samples_of(container_again, "bank2/00.wav");
    const double unit_snr = snr(unit_tone.samples, unit_back);
    std::printf("x1 %s: the tone of bank2/00.wav comes back at %.1f dB\n", container_path.c_str(), unit_snr);
    ZTEST_CHECK(unit_snr > 20.0);
    for (const auto &f : container_forms)
        if (f.first != "bank2/00.wav" && f.first != "index.txt")
            ZTEST_CHECK(container_again[f.first] == f.second);

    /* A voice stream becomes a tone of 440 Hz on the left and 660 Hz on the right. */
    const std::string stream_path = "data\\sound\\vda\\s190024.vds";
    std::vector<uint8_t> stream;
    ZTEST_CHECK(read_key(pack, stream_path, stream));
    Forms stream_forms, stream_again;
    ZTEST_CHECK(export_forms(m, nullptr, stream_path, stream, stream_forms) == 1);
    zgc::Sound voice = sound_of(stream_forms["sound.wav"]);
    ZTEST_CHECK(voice.rate == 48000 && voice.channels == 2);
    zgc::Sound voice_tone = voice;
    for (size_t i = 0; i < voice.frames(); i++) {
        voice_tone.samples[i * 2] = static_cast<int16_t>(std::lrint(10000.0 * std::sin(2.0 * kPi * 440.0 * i / 48000)));
        voice_tone.samples[i * 2 + 1] =
            static_cast<int16_t>(std::lrint(10000.0 * std::sin(2.0 * kPi * 660.0 * i / 48000)));
    }
    std::vector<uint8_t> stream_rebuilt;
    ZTEST_CHECK_EQ(import_forms(m, stream_path, stream, {{"sound.wav", wav_of(voice_tone)}}, stream_rebuilt, why),
                   Z_OK);
    ZTEST_CHECK(stream_rebuilt.size() == stream.size());
    ZTEST_CHECK(export_forms(m, nullptr, stream_path, stream_rebuilt, stream_again) == 1);
    const double stream_snr = snr(voice_tone.samples, samples_of(stream_again, "sound.wav"));
    std::printf("x1 %s: the tone comes back at %.1f dB\n", stream_path.c_str(), stream_snr);
    ZTEST_CHECK(stream_snr > 20.0);

    /* The mods: the bank's and the stream's forms in the generated layer. Kept for runs of the game. */
    const fs::path mod = out / "x1-tone";
    write_manifest(mod, "x1-tone", "x1");
    /* For the runs of the game every sample of the bank is a tone of 1000 Hz at middle C, and the
     * stream the tones above. */
    for (const auto &f : forms) {
        if (!contains(f.first, ".wav"))
            continue;
        zgc::Sound s = sound_of(f.second);
        s.samples = tone(s.frames(), 1, 1000.0, s.rate);
        write_file(mod_path(mod, bank_path + ".edit/" + f.first), wav_of(s));
    }
    write_file(mod_path(mod, stream_path + ".edit/sound.wav"), wav_of(voice_tone));
    const fs::path only_bank = out / "x1-bank";
    write_manifest(only_bank, "x1-bank", "x1");
    write_file(mod_path(only_bank, bank_path + ".edit/00.wav"), edited_forms["00.wav"]);
    write_file(mod_path(only_bank, bank_path + ".edit/01.wav"), edited_forms["01.wav"]);
    const ZGameDiscSpec discs[] = {{"disc 1", "SLUS_204.69", "SLUS-20469", 59940, nullptr, nullptr, nullptr}};
    ZGameModule module = {};
    module.id = "x1";
    module.discs = discs;
    module.disc_count = 1;
    module.main_pack = "main.zpk";
    module.modding = &m;
    std::vector<uint8_t> from_layer;
    ZTEST_CHECK(
        layer_file(module, folder, only_bank, out / "x1-cache", {"main.zpk", "render.zpk"}, bank_path, from_layer));
    std::vector<uint8_t> direct;
    ZTEST_CHECK_EQ(import_forms(m, bank_path, bank, edited_forms, direct, why), Z_OK);
    ZTEST_CHECK(from_layer == direct);
    zpk_close(pack);
}

/* ---- Episode II ---- */

void x2_data(const std::string &folder, const fs::path &out) {
    const ZGameModding &m = x2_game_modding;
    Totals totals;
    ZfsSystem *files = zfs_create(1);
    for (const char *p : {"main.zpk", "disc1.zpk", "disc2.zpk"})
        zfs_mount_pack(files, (folder + "/" + p).c_str(), 0, nullptr);
    zfs_set_disc(files, ZFS_DISC_ALL);
    std::string vsf_path, adx_path;
    for (const char *p : {"main.zpk", "disc1.zpk", "disc2.zpk"}) {
        int error = 0;
        ZpkPack *pack = zpk_open((folder + "/" + p).c_str(), &error);
        if (!pack)
            continue;
        std::vector<uint8_t> data;
        for (uint64_t i = 0, n = zpk_entry_count(pack); i < n; i++) {
            ZpkEntryInfo info;
            if (zpk_entry_info(pack, i, &info) != Z_OK)
                continue;
            const std::string key = info.key, l = lower(key);
            if ((!ends(l, ".vsf") && !ends(l, ".adx")) || !read_entry(pack, i, data))
                continue;
            round_trip(m, files, key, data, totals);
        }
        zpk_close(pack);
    }
    report("x2 files", totals);

    /* A sample bank: the first sample that is sound becomes a tone. */
    int error = 0;
    ZpkPack *main = zpk_open((folder + "/main.zpk").c_str(), &error);
    ZTEST_CHECK(main != nullptr);
    if (!main) {
        zfs_destroy(files);
        return;
    }
    vsf_path = "sound\\vsf\\break_cha.vsf";
    std::vector<uint8_t> bank, rebuilt;
    ZTEST_CHECK(read_key(main, vsf_path, bank));
    Forms forms, again;
    ZTEST_CHECK(export_forms(m, files, vsf_path, bank, forms) > 1);
    std::string first_name;
    for (const auto &f : forms)
        if (first_name.empty() && contains(f.first, ".wav"))
            first_name = f.first;
    const std::string index(forms["index.txt"].begin(), forms["index.txt"].end());
    std::printf("x2 %s, index.txt:\n%s", vsf_path.c_str(), index.c_str());
    ZTEST_CHECK(contains(index, "key "));
    zgc::Sound first = sound_of(forms[first_name]);
    zgc::Sound tone_sound = first;
    tone_sound.samples = tone(first.frames(), 1, 1000.0, first.rate);
    std::string why;
    ZTEST_CHECK_EQ(import_forms(m, vsf_path, bank, {{first_name, wav_of(tone_sound)}}, rebuilt, why), Z_OK);
    ZTEST_CHECK(rebuilt.size() == bank.size() && rebuilt != bank);
    ZTEST_CHECK(export_forms(m, files, vsf_path, rebuilt, again) == static_cast<int>(forms.size()));
    const double bank_snr = snr(tone_sound.samples, samples_of(again, first_name));
    std::printf("x2 %s: the tone of sample %s comes back at %.1f dB\n", vsf_path.c_str(), first_name.c_str(), bank_snr);
    ZTEST_CHECK(bank_snr > 20.0);
    zgc::Sound longer = first;
    longer.samples = tone(first.frames() * 400, 1, 1000.0, first.rate);
    ZTEST_CHECK(import_forms(m, vsf_path, bank, {{first_name, wav_of(longer)}}, rebuilt, why) == Z_ERROR_RANGE);
    ZTEST_CHECK(contains(why, "break_cha.vsf") && contains(why, "more than"));
    std::printf("x2: refused as it should: %s\n", why.c_str());
    ZTEST_CHECK(import_forms(m, vsf_path, bank, {{"00.wav", wav_of(first)}}, rebuilt, why) == Z_ERROR_FORMAT);
    ZTEST_CHECK(contains(why, "placeholder"));

    /* A looping stream: its first ten seconds become a tone, the rest and the loop stay. */
    adx_path = "sound\\adx\\fanfale01.adx";
    std::vector<uint8_t> adx, adx_rebuilt;
    ZTEST_CHECK(read_key(main, adx_path, adx));
    Forms adx_forms, adx_again;
    ZTEST_CHECK(export_forms(m, files, adx_path, adx, adx_forms) == 1);
    const zgc::Sound music = sound_of(adx_forms["sound.wav"]);
    ZTEST_CHECK(music.looped && music.channels == 2);
    zgc::Sound music_tone = music;
    const size_t edited = std::min<size_t>(music.frames(), 480000);
    for (size_t i = 0; i < edited; i++)
        for (int c = 0; c < 2; c++)
            music_tone.samples[i * 2 + static_cast<size_t>(c)] =
                static_cast<int16_t>(std::lrint(10000.0 * std::sin(2.0 * kPi * (c ? 880.0 : 440.0) * i / 48000)));
    ZTEST_CHECK_EQ(import_forms(m, adx_path, adx, {{"sound.wav", wav_of(music_tone)}}, adx_rebuilt, why), Z_OK);
    ZTEST_CHECK(adx_rebuilt.size() == adx.size());
    size_t same_tail = 0;
    const size_t start = adx.size() / 2;
    for (size_t i = start; i < adx.size() && i < adx_rebuilt.size(); i++)
        same_tail += adx[i] == adx_rebuilt[i] ? 1 : 0;
    std::printf("x2 %s: %.1f%% of the second half of the file kept byte for byte\n", adx_path.c_str(),
                100.0 * same_tail / (adx.size() - start));
    ZTEST_CHECK(same_tail * 100 > (adx.size() - start) * 99);
    ZTEST_CHECK(export_forms(m, files, adx_path, adx_rebuilt, adx_again) == 1);
    const zgc::Sound music_back = sound_of(adx_again["sound.wav"]);
    ZTEST_CHECK(music_back.looped && music_back.loop_start == music.loop_start &&
                music_back.loop_end == music.loop_end);
    std::vector<int16_t> head(music_tone.samples.begin(), music_tone.samples.begin() + static_cast<long>(edited * 2));
    const double adx_snr = snr(head, music_back.samples);
    std::printf("x2 %s: the tone comes back at %.1f dB\n", adx_path.c_str(), adx_snr);
    ZTEST_CHECK(adx_snr > 20.0);

    const fs::path mod = out / "x2-tone";
    write_manifest(mod, "x2-tone", "x2");
    write_file(mod_path(mod, vsf_path + ".edit/" + first_name), wav_of(tone_sound));
    write_file(mod_path(mod, adx_path + ".edit/sound.wav"), wav_of(music_tone));
    const ZGameDiscSpec discs[] = {{"disc 1", "SLUS_208.92", "SLUS-20892", 59940, "disc1.zpk", nullptr, nullptr},
                                   {"disc 2", "SLUS_211.33", "SLUS-21133", 59940, "disc2.zpk", nullptr, nullptr}};
    ZGameModule module = {};
    module.id = "x2";
    module.discs = discs;
    module.disc_count = 2;
    module.main_pack = "main.zpk";
    module.modding = &m;
    std::vector<uint8_t> from_layer, direct;
    fs::path only_bank = out / "x2-bank";
    write_manifest(only_bank, "x2-bank", "x2");
    write_file(mod_path(only_bank, vsf_path + ".edit/" + first_name), wav_of(tone_sound));
    ZTEST_CHECK(
        layer_file(module, folder, only_bank, out / "x2-cache", {"main.zpk", "render.zpk"}, vsf_path, from_layer));
    ZTEST_CHECK_EQ(import_forms(m, vsf_path, bank, {{first_name, wav_of(tone_sound)}}, direct, why), Z_OK);
    ZTEST_CHECK(from_layer == direct);
    zpk_close(main);
    zfs_destroy(files);
}

/* ---- Episode III ---- */

void x3_data(const std::string &folder, const fs::path &out) {
    const ZGameModding &m = x3_game_modding;
    Totals totals;
    ZfsSystem *files = zfs_create(1);
    for (const char *p : {"main.zpk", "disc1.zpk", "disc2.zpk"})
        zfs_mount_pack(files, (folder + "/" + p).c_str(), 0, nullptr);
    zfs_set_disc(files, ZFS_DISC_ALL);
    for (const char *p : {"main.zpk", "disc1.zpk", "disc2.zpk"}) {
        int error = 0;
        ZpkPack *pack = zpk_open((folder + "/" + p).c_str(), &error);
        if (!pack)
            continue;
        std::vector<uint8_t> data;
        for (uint64_t i = 0, n = zpk_entry_count(pack); i < n; i++) {
            ZpkEntryInfo info;
            if (zpk_entry_info(pack, i, &info) != Z_OK)
                continue;
            const std::string key = info.key, l = lower(key);
            if ((!ends(l, ".dap") && !ends(l, ".dat") && !ends(l, ".adx")) || !read_entry(pack, i, data))
                continue;
            if (data.empty()) /* empty placeholder file on disc 1 (e.g. snd\adx\mev\s050200_02_2shi.adx) */
                continue;
            round_trip(m, files, key, data, totals);
        }
        zpk_close(pack);
    }
    report("x3 files", totals);

    /* A DTPK bank list: the first sample becomes a tone, the others stay, and invalid edits are refused. */
    int error = 0;
    ZpkPack *main = zpk_open((folder + "/main.zpk").c_str(), &error);
    ZTEST_CHECK(main != nullptr);
    if (!main) {
        zfs_destroy(files);
        return;
    }
    const std::string dap_path = "snd\\dat\\Master.dap";
    std::vector<uint8_t> bank, rebuilt;
    ZTEST_CHECK(read_key(main, dap_path, bank));
    Forms forms, again;
    ZTEST_CHECK(export_forms(m, files, dap_path, bank, forms) > 1);
    std::string first_name;
    for (const auto &f : forms)
        if (first_name.empty() && contains(f.first, ".wav"))
            first_name = f.first;
    const std::string index(forms["index.txt"].begin(), forms["index.txt"].end());
    ZTEST_CHECK(contains(index, "tone "));
    zgc::Sound first = sound_of(forms[first_name]);
    zgc::Sound tone_sound = first;
    tone_sound.samples = tone(first.frames(), 1, 1000.0, first.rate);
    std::string why;
    ZTEST_CHECK_EQ(import_forms(m, dap_path, bank, {{first_name, wav_of(tone_sound)}}, rebuilt, why), Z_OK);
    ZTEST_CHECK(rebuilt.size() == bank.size() && rebuilt != bank);
    ZTEST_CHECK(export_forms(m, files, dap_path, rebuilt, again) == static_cast<int>(forms.size()));
    const double bank_snr = snr(tone_sound.samples, samples_of(again, first_name));
    std::printf("x3 %s: the tone of sample %s comes back at %.1f dB\n", dap_path.c_str(), first_name.c_str(), bank_snr);
    ZTEST_CHECK(bank_snr > 20.0);
    for (const auto &f : forms)
        if (f.first != first_name && f.first != "index.txt")
            ZTEST_CHECK(again[f.first] == f.second);
    zgc::Sound longer = first;
    const size_t extra = 28 * 4000;
    longer.samples = tone(first.frames() + extra, 1, 1000.0, first.rate);
    if (longer.looped)
        longer.loop_end += static_cast<uint32_t>(extra);
    ZTEST_CHECK(import_forms(m, dap_path, bank, {{first_name, wav_of(longer)}}, rebuilt, why) == Z_ERROR_RANGE);
    ZTEST_CHECK(contains(why, "Master.dap") && contains(why, "more than"));
    std::printf("x3: refused as it should: %s\n", why.c_str());
    zgc::Sound other_rate = first;
    other_rate.rate = first.rate == 48000 ? 24000 : 48000;
    ZTEST_CHECK_EQ(import_forms(m, dap_path, bank, {{first_name, wav_of(other_rate)}}, rebuilt, why), Z_ERROR_FORMAT);
    ZTEST_CHECK(contains(why, "rate"));
    zgc::Sound stereo = first;
    stereo.channels = 2;
    stereo.samples = tone(first.frames(), 2, 500.0, first.rate);
    ZTEST_CHECK_EQ(import_forms(m, dap_path, bank, {{first_name, wav_of(stereo)}}, rebuilt, why), Z_ERROR_FORMAT);
    ZTEST_CHECK(contains(why, "mono"));
    ZTEST_CHECK_EQ(import_forms(m, dap_path, bank, {{"e0-99.wav", wav_of(first)}}, rebuilt, why), Z_ERROR_FORMAT);
    ZTEST_CHECK(contains(why, "no such sample"));

    /* A looping stream: its first ten seconds become a tone, the rest and the loop stay. */
    const std::string adx_path = "snd\\adx\\B15.adx";
    std::vector<uint8_t> adx, adx_rebuilt;
    ZTEST_CHECK(read_key(main, adx_path, adx));
    Forms adx_forms, adx_again;
    ZTEST_CHECK(export_forms(m, files, adx_path, adx, adx_forms) == 1);
    const zgc::Sound music = sound_of(adx_forms["sound.wav"]);
    ZTEST_CHECK(music.looped && music.channels == 2);
    zgc::Sound music_tone = music;
    const size_t edited = std::min<size_t>(music.frames(), 480000);
    for (size_t i = 0; i < edited; i++)
        for (int c = 0; c < 2; c++)
            music_tone.samples[i * 2 + static_cast<size_t>(c)] = static_cast<int16_t>(
                std::lrint(10000.0 * std::sin(2.0 * kPi * (c ? 880.0 : 440.0) * i / music.rate)));
    ZTEST_CHECK_EQ(import_forms(m, adx_path, adx, {{"sound.wav", wav_of(music_tone)}}, adx_rebuilt, why), Z_OK);
    ZTEST_CHECK(adx_rebuilt.size() == adx.size());
    size_t same_tail = 0;
    const size_t start = adx.size() / 2;
    for (size_t i = start; i < adx.size() && i < adx_rebuilt.size(); i++)
        same_tail += adx[i] == adx_rebuilt[i] ? 1 : 0;
    std::printf("x3 %s: %.1f%% of the second half of the file kept byte for byte\n", adx_path.c_str(),
                100.0 * same_tail / (adx.size() - start));
    ZTEST_CHECK(same_tail * 100 > (adx.size() - start) * 99);
    ZTEST_CHECK(export_forms(m, files, adx_path, adx_rebuilt, adx_again) == 1);
    const zgc::Sound music_back = sound_of(adx_again["sound.wav"]);
    ZTEST_CHECK(music_back.looped && music_back.loop_start == music.loop_start &&
                music_back.loop_end == music.loop_end);
    std::vector<int16_t> head(music_tone.samples.begin(), music_tone.samples.begin() + static_cast<long>(edited * 2));
    const double adx_snr = snr(head, music_back.samples);
    std::printf("x3 %s: the tone comes back at %.1f dB\n", adx_path.c_str(), adx_snr);
    ZTEST_CHECK(adx_snr > 20.0);

    const fs::path mod = out / "x3-tone";
    write_manifest(mod, "x3-tone", "x3");
    write_file(mod_path(mod, dap_path + ".edit/" + first_name), wav_of(tone_sound));
    write_file(mod_path(mod, adx_path + ".edit/sound.wav"), wav_of(music_tone));
    const ZGameDiscSpec discs[] = {{"disc 1", "SLUS_213.89", "SLUS-21389", 59940, "disc1.zpk", "render1.zpk", nullptr},
                                   {"disc 2", "SLUS_214.17", "SLUS-21417", 59940, "disc2.zpk", "render2.zpk", nullptr}};
    ZGameModule module = {};
    module.id = "x3";
    module.discs = discs;
    module.disc_count = 2;
    module.main_pack = "main.zpk";
    module.modding = &m;
    std::vector<uint8_t> from_layer, direct;
    fs::path only_bank = out / "x3-bank";
    write_manifest(only_bank, "x3-bank", "x3");
    write_file(mod_path(only_bank, dap_path + ".edit/" + first_name), wav_of(tone_sound));
    ZTEST_CHECK(
        layer_file(module, folder, only_bank, out / "x3-cache", {"main.zpk", "render.zpk"}, dap_path, from_layer));
    ZTEST_CHECK_EQ(import_forms(m, dap_path, bank, {{first_name, wav_of(tone_sound)}}, direct, why), Z_OK);
    ZTEST_CHECK(from_layer == direct);
    zpk_close(main);
    zfs_destroy(files);
}

bool packs_present(const std::string &folder) {
    std::error_code ec;
    return fs::exists(folder + "/main.zpk", ec) && fs::exists(folder + "/render.zpk", ec);
}

} // namespace

int main(int argc, char **argv) {
    const fs::path out = fs::path(argc > 1 ? argv[1] : ".") / "sound_forms_work";
    std::error_code ec;
    fs::remove_all(out, ec);
    fs::create_directories(out, ec);
    codec_checks();
    const bool x1 = packs_present(ZOHAR_X1_DATA_DIR), x2 = packs_present(ZOHAR_X2_DATA_DIR),
               x3 = packs_present(ZOHAR_X3_DATA_DIR);
    if (!x1 && !x2 && !x3) {
        std::printf("no converted data of any game: skipped\n");
        return ztest_failures ? 1 : 77;
    }
    if (x1)
        x1_data(ZOHAR_X1_DATA_DIR, out);
    if (x2)
        x2_data(ZOHAR_X2_DATA_DIR, out);
    if (x3)
        x3_data(ZOHAR_X3_DATA_DIR, out);
    ZTEST_END();
}
