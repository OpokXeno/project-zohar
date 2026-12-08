/* zaudcmp: compares a reference recording with the port's recording of the same test item and
 * reports the audio metric (audcmp.h). The report holds numbers only, no sound. */
#include "audcmp.h"

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static int usage() {
    std::fprintf(stderr, "usage: zaudcmp <reference.wav> <port.wav> [options]\n"
                         "       zaudcmp stats <file.wav>   length, peak and RMS level, clipped samples and the\n"
                         "                                  span above -50 dB of one recording, as one JSON line\n"
                         "  --item <name>          name of the test item in the report\n"
                         "  --json <file>          also write the result as JSON\n"
                         "  --report <file>        also write the text report to a file (appended)\n"
                         "  --skip <seconds>       leave out the first seconds of the reference\n"
                         "  --length <seconds>     compare at most this much of the reference\n"
                         "  --port-skip <seconds>  leave out the first seconds of the port recording (a\n"
                         "                         segment of a long run; the search window applies after it)\n"
                         "  --port-length <seconds> keep at most this much of the port recording\n"
                         "  --search <ms>          alignment search window (default 2000)\n"
                         "  --envelope <dB>        envelope tolerance (default 1.5)\n"
                         "  --share <percent>      share of windows within it (default 95)\n"
                         "  --band <dB>            third-octave band tolerance (default 2)\n"
                         "  --onset <ms>           onset tolerance (default 5)\n"
                         "  --onsets-only          pair onsets with onsets alone, without the weaker peaks\n"
                         "                         kept as partners (the detector before them)\n"
                         "exit status: 0 pass, 1 fail, 2 bad input\n");
    return 2;
}

/* Keeps [skip, skip + length) of a recording. */
static void trim(audcmp::Sound &s, double skip, double length) {
    const size_t frames = s.frames();
    if (skip < 0 || !std::isfinite(skip))
        skip = 0;
    const double begin_f = skip * s.rate;
    size_t begin = begin_f >= static_cast<double>(frames) ? frames : static_cast<size_t>(begin_f);
    size_t end = frames;
    if (length > 0 && std::isfinite(length)) {
        const double span_f = length * s.rate;
        if (span_f < static_cast<double>(frames - begin))
            end = begin + static_cast<size_t>(span_f);
    }
    for (auto &c : s.samples)
        c = std::vector<float>(c.begin() + static_cast<std::ptrdiff_t>(begin),
                               c.begin() + static_cast<std::ptrdiff_t>(end));
}

static std::string json_escape(const char *text) {
    std::string out = "\"";
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(text); *p; p++) {
        if (*p == '"' || *p == '\\') {
            out += '\\';
            out += static_cast<char>(*p);
        } else if (*p == '\b') {
            out += "\\b";
        } else if (*p == '\f') {
            out += "\\f";
        } else if (*p == '\n') {
            out += "\\n";
        } else if (*p == '\r') {
            out += "\\r";
        } else if (*p == '\t') {
            out += "\\t";
        } else if (*p < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\u%04x", *p);
            out += buf;
        } else {
            out += static_cast<char>(*p);
        }
    }
    return out + "\"";
}

/* The manifest line of one recording. Clipped samples are those at full scale. The sound span
 * is the first and last 10 ms window above -50 dB. */
static int stats(const char *path) {
    audcmp::Sound s;
    std::string error;
    if (!audcmp::read_wav(path, &s, &error)) {
        std::fprintf(stderr, "zaudcmp: %s\n", error.c_str());
        return 2;
    }
    double peak = 0, sum = 0;
    long long clipped = 0;
    for (const auto &c : s.samples) {
        for (float v : c) {
            const double a = v < 0 ? -v : v;
            if (a > peak)
                peak = a;
            if (a >= 32767.0 / 32768.0)
                clipped++;
            sum += static_cast<double>(v) * v;
        }
    }
    const size_t n = s.frames() * static_cast<size_t>(s.channels);
    const size_t window = static_cast<size_t>(s.rate / 100);
    double first = -1, last = -1;
    for (const auto &c : s.samples) {
        const std::vector<double> levels = audcmp::window_levels(c, 0, c.size(), window);
        for (size_t i = 0; i < levels.size(); i++) {
            if (levels[i] > -50.0) {
                const double at = static_cast<double>(i) / 100.0;
                if (first < 0 || at < first)
                    first = at;
                if (at + 0.01 > last)
                    last = at + 0.01;
            }
        }
    }
    auto db = [](double x) { return x > 0 ? 20.0 * std::log10(x) : -120.0; };
    const std::string escaped = json_escape(path);
    std::printf("{\"file\": %s, \"rate\": %d, \"channels\": %d, \"seconds\": %.3f, \"peak_dbfs\": %.2f, "
                "\"rms_dbfs\": %.2f, \"clipped_samples\": %lld, \"sound_from\": %.2f, \"sound_to\": %.2f, "
                "\"silent\": %s}\n",
                escaped.c_str(), s.rate, s.channels, static_cast<double>(s.frames()) / s.rate, db(peak),
                db(n ? std::sqrt(sum / static_cast<double>(n)) : 0), clipped, first, last,
                first < 0 ? "true" : "false");
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 3 && !std::strcmp(argv[1], "stats"))
        return stats(argv[2]);
    if (argc < 3)
        return usage();
    audcmp::Thresholds t;
    std::string item, json_path, report_path;
    double skip = 0, length = 0, port_skip = 0, port_length = 0;
    for (int i = 3; i < argc; i++) {
        if (!std::strcmp(argv[i], "--onsets-only")) {
            t.onset_candidates = false;
            continue;
        }
        if (i + 1 >= argc)
            return usage();
        const char *o = argv[i];
        const char *v = argv[++i];
        if (!std::strcmp(o, "--item"))
            item = v;
        else if (!std::strcmp(o, "--json"))
            json_path = v;
        else if (!std::strcmp(o, "--report"))
            report_path = v;
        else if (!std::strcmp(o, "--skip"))
            skip = std::atof(v);
        else if (!std::strcmp(o, "--length"))
            length = std::atof(v);
        else if (!std::strcmp(o, "--port-skip"))
            port_skip = std::atof(v);
        else if (!std::strcmp(o, "--port-length"))
            port_length = std::atof(v);
        else if (!std::strcmp(o, "--search"))
            t.align_search_ms = std::atof(v);
        else if (!std::strcmp(o, "--envelope"))
            t.envelope_tolerance_db = std::atof(v);
        else if (!std::strcmp(o, "--share"))
            t.envelope_share = std::atof(v) / 100.0;
        else if (!std::strcmp(o, "--band"))
            t.band_tolerance_db = std::atof(v);
        else if (!std::strcmp(o, "--onset"))
            t.onset_tolerance_ms = std::atof(v);
        else
            return usage();
    }
    if (skip < 0 || length < 0 || port_skip < 0 || port_length < 0 || !std::isfinite(skip) || !std::isfinite(length) ||
        !std::isfinite(port_skip) || !std::isfinite(port_length)) {
        std::fprintf(stderr, "zaudcmp: skip and length must be non-negative\n");
        return 2;
    }
    audcmp::Sound reference, port;
    std::string error;
    if (!audcmp::read_wav(argv[1], &reference, &error) || !audcmp::read_wav(argv[2], &port, &error)) {
        std::fprintf(stderr, "zaudcmp: %s\n", error.c_str());
        return 2;
    }
    if (skip > 0 || length > 0)
        trim(reference, skip, length);
    if (port_skip > 0 || port_length > 0)
        trim(port, port_skip, port_length);
    audcmp::Result result;
    if (!audcmp::compare(reference, port, t, &result, &error)) {
        std::fprintf(stderr, "zaudcmp: %s\n", error.c_str());
        return 2;
    }
    const std::string text = audcmp::format_text(item, result, t);
    std::fputs(text.c_str(), stdout);
    if (!report_path.empty()) {
        if (FILE *f = std::fopen(report_path.c_str(), "a")) {
            std::fputs(text.c_str(), f);
            std::fclose(f);
        } else {
            std::fprintf(stderr, "zaudcmp: cannot write '%s'\n", report_path.c_str());
            return 2;
        }
    }
    if (!json_path.empty()) {
        if (FILE *f = std::fopen(json_path.c_str(), "w")) {
            const std::string json = audcmp::format_json(item, result, t);
            std::fputs(json.c_str(), f);
            std::fclose(f);
        } else {
            std::fprintf(stderr, "zaudcmp: cannot write '%s'\n", json_path.c_str());
            return 2;
        }
    }
    return result.pass ? 0 : 1;
}
