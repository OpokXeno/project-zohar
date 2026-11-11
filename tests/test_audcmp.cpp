/* The audio metric of zaudcmp on signals made here: tones, bursts, a shaped envelope and
 * filtered noise. */
#include "audcmp.h"
#include "ztest.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

const int kRate = 48000;
const double kPi = 3.14159265358979323846;

struct Note {
    double start;  /* seconds */
    double length; /* seconds */
    double frequency;
};

/* A melody of decaying notes with a 5 ms attack, the shape of a plucked instrument. shift_from
 * and shift move the notes from that index on by shift seconds. */
std::vector<Note> melody(int shift_from = 1000, double shift = 0) {
    std::vector<Note> notes;
    const double frequencies[5] = {220.0, 330.0, 262.0, 392.0, 523.0};
    double t = 0.1;
    for (int i = 0; i < 13; i++) {
        const double length = 0.12 + 0.05 * (i % 3);
        notes.push_back({t + (i >= shift_from ? shift : 0), length, frequencies[i % 5]});
        t += length + 0.07 + 0.02 * (i % 2);
    }
    return notes;
}

std::vector<float> render(const std::vector<Note> &notes, double seconds, double gain_db = 0, double decay = 0.08) {
    std::vector<float> x(static_cast<size_t>(seconds * kRate), 0.0f);
    const double gain = 0.3 * std::pow(10.0, gain_db / 20.0);
    for (const Note &n : notes) {
        const size_t begin = static_cast<size_t>(n.start * kRate);
        const size_t length = static_cast<size_t>((n.length + 0.15) * kRate);
        for (size_t i = 0; i < length && begin + i < x.size(); i++) {
            const double t = static_cast<double>(i) / kRate;
            double env = t < 0.005 ? t / 0.005 : std::exp(-(t - 0.005) / decay);
            if (t > n.length)
                env *= std::exp(-(t - n.length) / 0.02);
            const double v = std::sin(2 * kPi * n.frequency * t) + 0.3 * std::sin(2 * kPi * 3 * n.frequency * t);
            x[begin + i] += static_cast<float>(gain * env * v);
        }
    }
    return x;
}

audcmp::Sound mono(const std::vector<float> &x) {
    audcmp::Sound s;
    s.rate = kRate;
    s.channels = 1;
    s.samples.push_back(x);
    return s;
}

std::vector<float> delayed(const std::vector<float> &x, long samples) {
    std::vector<float> y;
    if (samples >= 0) {
        y.assign(static_cast<size_t>(samples), 0.0f);
        y.insert(y.end(), x.begin(), x.end());
    } else {
        y.assign(x.begin() + (-samples), x.end());
    }
    return y;
}

/* White noise from a fixed generator, and the same noise through a one-pole low-pass filter. */
std::vector<float> noise(double seconds, double amplitude, double lowpass_hz = 0) {
    std::vector<float> x(static_cast<size_t>(seconds * kRate));
    uint32_t state = 12345u;
    double y = 0;
    const double a = lowpass_hz > 0 ? std::exp(-2 * kPi * lowpass_hz / kRate) : 0;
    for (float &v : x) {
        state = state * 1664525u + 1013904223u;
        const double white = (static_cast<double>(state >> 8) / 8388608.0 - 1.0) * amplitude;
        y = a * y + (1 - a) * white;
        v = static_cast<float>(lowpass_hz > 0 ? y : white);
    }
    return x;
}

bool compare(const std::vector<float> &a, const std::vector<float> &b, audcmp::Result *r) {
    std::string error;
    const bool ok = audcmp::compare(mono(a), mono(b), audcmp::Thresholds(), r, &error);
    if (!ok)
        std::printf("compare: %s\n", error.c_str());
    return ok;
}

void put16(std::vector<uint8_t> &v, unsigned x) {
    v.push_back(static_cast<uint8_t>(x));
    v.push_back(static_cast<uint8_t>(x >> 8));
}
void put32(std::vector<uint8_t> &v, unsigned x) {
    put16(v, x & 0xFFFF);
    put16(v, x >> 16);
}

} // namespace

int main() {
    audcmp::Result r;

    /* Levels: a full-scale sine reads 0 dB, half of it -6.02 dB. */
    {
        std::vector<float> s(kRate);
        for (size_t i = 0; i < s.size(); i++)
            s[i] = static_cast<float>(std::sin(2 * kPi * 1000.0 * static_cast<double>(i) / kRate));
        const std::vector<double> l = audcmp::window_levels(s, 0, s.size(), 480);
        ZTEST_CHECK_EQ(l.size(), 100u);
        ZTEST_CHECK(std::fabs(l[50]) < 0.01);
        for (float &v : s)
            v *= 0.5f;
        ZTEST_CHECK(std::fabs(audcmp::window_levels(s, 0, s.size(), 480)[10] + 6.02) < 0.01);
        /* Its third-octave band is the 1 kHz band at -6.02 dB, the others are far below. */
        const std::vector<audcmp::Band> bands = audcmp::third_octave_levels(s, 0, s.size(), kRate, 100, 16000);
        ZTEST_CHECK_EQ(bands.size(), 23u);
        for (const audcmp::Band &b : bands) {
            if (std::fabs(b.centre_hz - 1000.0) < 1)
                ZTEST_CHECK(std::fabs(b.reference_db + 6.02) < 0.05);
            else if (b.centre_hz < 700 || b.centre_hz > 1400)
                ZTEST_CHECK(b.reference_db < -60);
        }
    }

    /* Onsets of a burst train are found once each, with the spacing of the bursts. */
    {
        const std::vector<Note> notes = melody();
        const std::vector<float> x = render(notes, 4.0);
        const std::vector<double> o = audcmp::onsets(x, 0, x.size(), kRate);
        ZTEST_CHECK_EQ(o.size(), notes.size());
        for (size_t i = 1; i < o.size() && i < notes.size(); i++)
            ZTEST_CHECK(std::fabs((o[i] - o[i - 1]) - (notes[i].start - notes[i - 1].start)) < 0.0015);
    }

    const std::vector<float> ref = render(melody(), 4.0);

    /* The same recording passes every measure with no difference. */
    ZTEST_CHECK(compare(ref, ref, &r));
    ZTEST_CHECK(r.pass && r.lag_samples == 0);
    ZTEST_CHECK(r.channels[0].share_within == 1.0 && r.channels[0].max_band_difference_db == 0.0);
    ZTEST_CHECK_EQ(r.channels[0].matched_onsets, 13);

    /* A port recording that starts later or earlier is aligned to the sample. */
    ZTEST_CHECK(compare(ref, delayed(ref, 1234), &r));
    ZTEST_CHECK_EQ(r.lag_samples, 1234);
    ZTEST_CHECK(r.pass);
    ZTEST_CHECK(compare(ref, delayed(ref, -500), &r));
    ZTEST_CHECK_EQ(r.lag_samples, -500);
    ZTEST_CHECK(r.pass);

    /* A level 1 dB higher passes, 1.8 dB fails the envelope only, 2.5 dB fails the spectrum too. */
    ZTEST_CHECK(compare(ref, render(melody(), 4.0, 1.0), &r));
    ZTEST_CHECK(r.pass && std::fabs(r.channels[0].mean_difference_db - 1.0) < 0.01);
    ZTEST_CHECK(compare(ref, render(melody(), 4.0, 1.8), &r));
    ZTEST_CHECK(!r.envelope_pass && r.spectrum_pass && r.timing_pass && !r.pass);
    ZTEST_CHECK(compare(ref, render(melody(), 4.0, 2.5), &r));
    ZTEST_CHECK(!r.envelope_pass && !r.spectrum_pass);
    ZTEST_CHECK(std::fabs(r.channels[0].max_band_difference_db - 2.5) < 0.05);

    /* Notes that come 3 ms late after the ninth pass the timing, 8 ms late fail it. The alignment
     * follows the nine notes on time (within a millisecond). */
    ZTEST_CHECK(compare(ref, render(melody(9, 0.003), 4.0), &r));
    ZTEST_CHECK(std::llabs(r.lag_samples) <= 48 && r.timing_pass);
    ZTEST_CHECK(std::fabs(r.channels[0].max_onset_offset_ms - 3.0) < 1.5);
    ZTEST_CHECK(compare(ref, render(melody(9, 0.008), 4.0), &r));
    ZTEST_CHECK(std::llabs(r.lag_samples) <= 48 && !r.timing_pass && !r.pass);
    ZTEST_CHECK(std::fabs(r.channels[0].max_onset_offset_ms - 8.0) < 1.5);

    /* A decay that is 30% slower changes the envelope of every note tail. */
    ZTEST_CHECK(compare(ref, render(melody(), 4.0, 0, 0.104), &r));
    ZTEST_CHECK(!r.envelope_pass && r.timing_pass);
    ZTEST_CHECK(r.channels[0].share_within < 0.9);

    /* Filtered noise: the same noise passes, the low-passed noise fails in the high bands only. */
    {
        const std::vector<float> white = noise(3.0, 0.3);
        ZTEST_CHECK(compare(white, white, &r));
        ZTEST_CHECK(r.pass);
        ZTEST_CHECK(r.lag_samples == 0);
        const std::vector<float> dull = noise(3.0, 0.3, 4000);
        audcmp::Sound a = mono(white), b = mono(dull);
        std::string error;
        audcmp::Thresholds t;
        t.align_search_ms = 0; /* noise has no envelope to align on */
        ZTEST_CHECK(audcmp::compare(a, b, t, &r, &error));
        ZTEST_CHECK(!r.spectrum_pass);
        ZTEST_CHECK(r.channels[0].max_band_centre_hz >= 5000);
        for (const audcmp::Band &band : r.channels[0].bands) {
            if (band.centre_hz <= 400)
                ZTEST_CHECK(std::fabs(band.port_db - band.reference_db) < 0.6);
        }
    }

    /* Windows below -50 dB in both recordings do not count: a quiet tail at -60 dB against one
     * at -70 dB leaves the verdict alone. */
    {
        std::vector<float> a = render(melody(), 4.0), b = a;
        for (size_t i = static_cast<size_t>(3.2 * kRate); i < a.size(); i++) {
            const double v = std::sin(2 * kPi * 300.0 * static_cast<double>(i) / kRate);
            a[i] = static_cast<float>(v * std::pow(10.0, -60.0 / 20.0));
            b[i] = static_cast<float>(v * std::pow(10.0, -70.0 / 20.0));
        }
        ZTEST_CHECK(compare(a, b, &r));
        ZTEST_CHECK(r.envelope_pass && r.channels[0].counted_windows < r.channels[0].windows);
    }

    /* A stereo pair against a mono recording compares each side with the mono signal. */
    {
        audcmp::Sound st;
        st.rate = kRate;
        st.channels = 2;
        st.samples = {ref, ref};
        std::string error;
        ZTEST_CHECK(audcmp::compare(st, mono(ref), audcmp::Thresholds(), &r, &error));
        ZTEST_CHECK(r.pass && r.channels.size() == 2);
        /* A missing right side fails. */
        st.samples[1].assign(ref.size(), 0.0f);
        ZTEST_CHECK(audcmp::compare(st, st, audcmp::Thresholds(), &r, &error) && r.pass);
        audcmp::Sound full = st;
        full.samples[1] = ref;
        ZTEST_CHECK(audcmp::compare(full, st, audcmp::Thresholds(), &r, &error));
        ZTEST_CHECK(r.channels[0].envelope_pass && !r.channels[1].envelope_pass && !r.pass);
    }

    /* Different rates cannot be compared. */
    {
        audcmp::Sound a = mono(ref), b = mono(ref);
        b.rate = 44100;
        std::string error;
        ZTEST_CHECK(!audcmp::compare(a, b, audcmp::Thresholds(), &r, &error));
    }

    /* WAV parsing: a 16-bit stereo file with an extra chunk before the data. */
    {
        std::vector<uint8_t> w;
        const char *riff = "RIFF", *wave = "WAVEfmt ", *list = "LIST", *data = "data";
        w.insert(w.end(), riff, riff + 4);
        put32(w, 0);
        w.insert(w.end(), wave, wave + 8);
        put32(w, 16);
        put16(w, 1);
        put16(w, 2);
        put32(w, 48000);
        put32(w, 48000 * 4);
        put16(w, 4);
        put16(w, 16);
        w.insert(w.end(), list, list + 4);
        put32(w, 3);
        w.push_back(1);
        w.push_back(2);
        w.push_back(3);
        w.push_back(0); /* pad byte of the odd chunk */
        w.insert(w.end(), data, data + 4);
        put32(w, 8);
        put16(w, 0x4000);
        put16(w, 0x8000);
        put16(w, 0xC000);
        put16(w, 0x7FFF);
        audcmp::Sound s;
        std::string error;
        ZTEST_CHECK(audcmp::parse_wav(w.data(), w.size(), &s, &error));
        ZTEST_CHECK(s.rate == 48000 && s.channels == 2 && s.frames() == 2);
        ZTEST_CHECK(s.samples[0][0] == 0.5f && s.samples[1][0] == -1.0f && s.samples[0][1] == -0.5f);
        w[0] = 'X';
        ZTEST_CHECK(!audcmp::parse_wav(w.data(), w.size(), &s, &error));
    }
    ZTEST_END();
}
