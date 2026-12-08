#include "audcmp.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

namespace audcmp {

namespace {

const double kPi = 3.14159265358979323846;
/* Levels are in dB relative to a full-scale sine (AES17): a full-scale sine reads 0 dB. */
const double kSineOffsetDb = 3.0103;
const double kSilentDb = -120.0;

double to_db(double mean_square) {
    if (mean_square <= 0)
        return kSilentDb;
    const double db = 10.0 * std::log10(mean_square) + kSineOffsetDb;
    return db < kSilentDb ? kSilentDb : db;
}

uint32_t le32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}
uint16_t le16(const uint8_t *p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

/* In-place radix-2 transform. n is a power of two. */
void fft(std::vector<std::complex<double>> &a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; i++) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double angle = -2.0 * kPi / static_cast<double>(len);
        const std::complex<double> wl(std::cos(angle), std::sin(angle));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0, 0.0);
            for (size_t k = 0; k < len / 2; k++) {
                const std::complex<double> u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

std::vector<double> hann(size_t n) {
    std::vector<double> w(n);
    for (size_t i = 0; i < n; i++)
        w[i] = 0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(n));
    return w;
}

/* The mean of the channels, or the one channel. */
std::vector<float> mono(const Sound &s) {
    if (s.channels == 1)
        return s.samples[0];
    std::vector<float> m(s.frames());
    for (size_t i = 0; i < m.size(); i++) {
        double sum = 0;
        for (int c = 0; c < s.channels; c++)
            sum += s.samples[static_cast<size_t>(c)][i];
        m[i] = static_cast<float>(sum / s.channels);
    }
    return m;
}

/* RMS envelope: windows of window samples every hop samples. */
std::vector<double> rms_envelope(const std::vector<float> &x, size_t window, size_t hop) {
    std::vector<double> prefix(x.size() + 1, 0.0);
    for (size_t i = 0; i < x.size(); i++)
        prefix[i + 1] = prefix[i] + static_cast<double>(x[i]) * x[i];
    std::vector<double> e;
    for (size_t start = 0; start + window <= x.size(); start += hop)
        e.push_back(std::sqrt((prefix[start + window] - prefix[start]) / static_cast<double>(window)));
    return e;
}

/* Pearson correlation of a[i] and b[i + lag] over their overlap. */
double correlation_at(const std::vector<double> &a, const std::vector<double> &b, int64_t lag) {
    const int64_t na = static_cast<int64_t>(a.size()), nb = static_cast<int64_t>(b.size());
    const int64_t begin = std::max<int64_t>(0, -lag), end = std::min<int64_t>(na, nb - lag);
    if (end - begin < 8)
        return -2.0;
    double sa = 0, sb = 0;
    for (int64_t i = begin; i < end; i++) {
        sa += a[static_cast<size_t>(i)];
        sb += b[static_cast<size_t>(i + lag)];
    }
    const double n = static_cast<double>(end - begin), ma = sa / n, mb = sb / n;
    double sab = 0, saa = 0, sbb = 0;
    for (int64_t i = begin; i < end; i++) {
        const double da = a[static_cast<size_t>(i)] - ma, db = b[static_cast<size_t>(i + lag)] - mb;
        sab += da * db;
        saa += da * da;
        sbb += db * db;
    }
    if (saa <= 0 || sbb <= 0)
        return 0.0;
    return sab / std::sqrt(saa * sbb);
}

double percentile(std::vector<double> v, double p) {
    if (v.empty())
        return 0;
    std::sort(v.begin(), v.end());
    const size_t at = static_cast<size_t>(std::ceil(p * static_cast<double>(v.size()))) - 1;
    return v[std::min(at, v.size() - 1)];
}

ChannelResult compare_channel(const std::vector<float> &ref, const std::vector<float> &port, size_t ref_begin,
                              size_t port_begin, size_t count, int rate, const Thresholds &t) {
    ChannelResult r;
    /* Levels of the whole compared span. */
    double sr = 0, sp = 0;
    for (size_t i = 0; i < count; i++) {
        sr += static_cast<double>(ref[ref_begin + i]) * ref[ref_begin + i];
        sp += static_cast<double>(port[port_begin + i]) * port[port_begin + i];
    }
    r.reference_rms_db = to_db(count ? sr / static_cast<double>(count) : 0);
    r.port_rms_db = to_db(count ? sp / static_cast<double>(count) : 0);

    /* Envelope. */
    const size_t window = static_cast<size_t>(std::lround(t.window_ms * rate / 1000.0));
    const std::vector<double> lr = window_levels(ref, ref_begin, count, window);
    const std::vector<double> lp = window_levels(port, port_begin, count, window);
    std::vector<double> differences;
    double sum_difference = 0;
    r.windows = static_cast<int>(lr.size());
    for (size_t i = 0; i < lr.size(); i++) {
        if (lr[i] <= t.envelope_floor_db && lp[i] <= t.envelope_floor_db)
            continue;
        const double d = lp[i] - lr[i];
        differences.push_back(std::fabs(d));
        sum_difference += d;
        if (std::fabs(d) <= t.envelope_tolerance_db)
            r.windows_within++;
    }
    r.counted_windows = static_cast<int>(differences.size());
    r.share_within = r.counted_windows ? static_cast<double>(r.windows_within) / r.counted_windows : 1.0;
    r.mean_difference_db = r.counted_windows ? sum_difference / r.counted_windows : 0.0;
    r.p95_abs_difference_db = percentile(differences, 0.95);
    r.envelope_pass = r.share_within >= t.envelope_share;

    /* Spectrum. */
    r.bands = third_octave_levels(ref, ref_begin, count, rate, t.band_low_hz, t.band_high_hz);
    const std::vector<Band> pb = third_octave_levels(port, port_begin, count, rate, t.band_low_hz, t.band_high_hz);
    double loudest_ref = kSilentDb, loudest_port = kSilentDb;
    for (size_t i = 0; i < r.bands.size(); i++) {
        r.bands[i].port_db = pb[i].reference_db;
        loudest_ref = std::max(loudest_ref, r.bands[i].reference_db);
        loudest_port = std::max(loudest_port, r.bands[i].port_db);
    }
    r.spectrum_pass = true;
    for (Band &b : r.bands) {
        const bool ref_counts = b.reference_db > t.band_floor_db && b.reference_db >= loudest_ref - t.band_range_db;
        const bool port_counts = b.port_db > t.band_floor_db && b.port_db >= loudest_port - t.band_range_db;
        b.counted = ref_counts || port_counts;
        if (!b.counted)
            continue;
        const double d = std::fabs(b.port_db - b.reference_db);
        if (d > r.max_band_difference_db) {
            r.max_band_difference_db = d;
            r.max_band_centre_hz = b.centre_hz;
        }
        if (d > t.band_tolerance_db)
            r.spectrum_pass = false;
    }

    /* Timing: mutual nearest onsets within the pairing distance. A partner may be an onset or a
     * candidate of the other recording. */
    std::vector<double> orf, opt, ref_weak, port_weak;
    onsets_with_candidates(ref, ref_begin, count, rate, t.onset_candidates, &orf, &ref_weak);
    onsets_with_candidates(port, port_begin, count, rate, t.onset_candidates, &opt, &port_weak);
    std::vector<double> ref_all = orf, port_all = opt;
    ref_all.insert(ref_all.end(), ref_weak.begin(), ref_weak.end());
    port_all.insert(port_all.end(), port_weak.begin(), port_weak.end());
    std::sort(ref_all.begin(), ref_all.end());
    std::sort(port_all.begin(), port_all.end());
    r.reference_onsets = static_cast<int>(orf.size());
    r.port_onsets = static_cast<int>(opt.size());
    auto nearest = [](const std::vector<double> &v, double x) {
        size_t best = 0;
        double best_d = 1e30;
        const auto it = std::lower_bound(v.begin(), v.end(), x);
        const size_t at = static_cast<size_t>(it - v.begin());
        for (size_t k = at > 0 ? at - 1 : 0; k < std::min(v.size(), at + 1); k++) {
            if (std::fabs(v[k] - x) < best_d) {
                best_d = std::fabs(v[k] - x);
                best = k;
            }
        }
        return best;
    };
    std::vector<double> offsets;
    for (size_t i = 0; i < orf.size() && !port_all.empty(); i++) {
        const size_t j = nearest(port_all, orf[i]);
        if (ref_all[nearest(ref_all, port_all[j])] != orf[i])
            continue;
        const double offset_ms = (port_all[j] - orf[i]) * 1000.0;
        if (std::fabs(offset_ms) > t.onset_pair_ms)
            continue;
        offsets.push_back(std::fabs(offset_ms));
        if (std::fabs(offset_ms) <= t.onset_tolerance_ms)
            r.onsets_within++;
        if (std::fabs(offset_ms) > std::fabs(r.max_onset_offset_ms))
            r.max_onset_offset_ms = offset_ms;
    }
    r.matched_onsets = static_cast<int>(offsets.size());
    r.median_onset_offset_ms = percentile(offsets, 0.5);
    if (orf.empty())
        r.timing_pass = opt.empty();
    else
        r.timing_pass =
            r.onsets_within == r.matched_onsets &&
            static_cast<double>(r.matched_onsets) >= t.onset_matched_share * static_cast<double>(orf.size());
    return r;
}

void json_number(std::string &s, const char *name, double v, bool comma = true) {
    char buffer[96];
    std::snprintf(buffer, sizeof(buffer), "\"%s\": %.3f%s", name, v, comma ? ", " : "");
    s += buffer;
}
void json_int(std::string &s, const char *name, long long v, bool comma = true) {
    char buffer[96];
    std::snprintf(buffer, sizeof(buffer), "\"%s\": %lld%s", name, v, comma ? ", " : "");
    s += buffer;
}
void json_bool(std::string &s, const char *name, bool v, bool comma = true) {
    s += "\"";
    s += name;
    s += v ? "\": true" : "\": false";
    if (comma)
        s += ", ";
}
std::string json_string(const std::string &v) {
    std::string out = "\"";
    for (char c : v) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            out += ' ';
        } else {
            out += c;
        }
    }
    return out + "\"";
}

} // namespace

bool parse_wav(const uint8_t *data, size_t size, Sound *out, std::string *error) {
    auto fail = [&](const char *message) {
        if (error)
            *error = message;
        return false;
    };
    if (size < 12 || std::memcmp(data, "RIFF", 4) != 0 || std::memcmp(data + 8, "WAVE", 4) != 0)
        return fail("not a RIFF WAVE file");
    int format = 0, channels = 0, bits = 0;
    uint32_t rate = 0;
    const uint8_t *body = nullptr;
    size_t body_size = 0;
    size_t at = 12;
    while (at + 8 <= size) {
        const uint32_t chunk = le32(data + at + 4);
        const uint8_t *p = data + at + 8;
        const size_t avail = std::min<size_t>(chunk, size - at - 8);
        if (std::memcmp(data + at, "fmt ", 4) == 0 && avail >= 16) {
            format = le16(p);
            channels = le16(p + 2);
            rate = le32(p + 4);
            bits = le16(p + 14);
            if (format == 0xFFFE && avail >= 26)
                format = le16(p + 24); /* the sub-format of an extensible header */
        } else if (std::memcmp(data + at, "data", 4) == 0) {
            body = p;
            body_size = avail;
        }
        at += 8 + static_cast<size_t>(chunk) + (chunk & 1);
    }
    if (!format || !body)
        return fail("no fmt or data chunk");
    if (channels < 1 || channels > 2)
        return fail("only mono and stereo files are compared");
    const bool is_float = format == 3 && bits == 32;
    if (!(format == 1 && (bits == 16 || bits == 24 || bits == 32)) && !is_float)
        return fail("the samples are not 16-, 24- or 32-bit integers or 32-bit floats");
    const size_t bytes = static_cast<size_t>(bits / 8);
    const size_t frames = body_size / (bytes * static_cast<size_t>(channels));
    out->rate = static_cast<int>(rate);
    out->channels = channels;
    out->samples.assign(static_cast<size_t>(channels), std::vector<float>(frames));
    for (size_t f = 0; f < frames; f++) {
        for (int c = 0; c < channels; c++) {
            const uint8_t *p = body + (f * static_cast<size_t>(channels) + static_cast<size_t>(c)) * bytes;
            float v = 0;
            if (is_float) {
                std::memcpy(&v, p, 4);
            } else if (bits == 16) {
                v = static_cast<float>(static_cast<int16_t>(le16(p))) / 32768.0f;
            } else if (bits == 24) {
                const int32_t s =
                    static_cast<int32_t>((static_cast<uint32_t>(p[0]) << 8) | (static_cast<uint32_t>(p[1]) << 16) |
                                         (static_cast<uint32_t>(p[2]) << 24)) >>
                    8;
                v = static_cast<float>(s) / 8388608.0f;
            } else {
                v = static_cast<float>(static_cast<double>(static_cast<int32_t>(le32(p))) / 2147483648.0);
            }
            out->samples[static_cast<size_t>(c)][f] = v;
        }
    }
    return true;
}

bool read_wav(const std::string &path, Sound *out, std::string *error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        if (error)
            *error = "cannot open '" + path + "'";
        return false;
    }
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (!parse_wav(data.data(), data.size(), out, error)) {
        if (error)
            *error = path + ": " + *error;
        return false;
    }
    return true;
}

std::vector<double> window_levels(const std::vector<float> &x, size_t begin, size_t count, size_t window) {
    std::vector<double> levels;
    if (window == 0)
        return levels;
    for (size_t w = 0; (w + 1) * window <= count; w++) {
        double sum = 0;
        for (size_t i = 0; i < window; i++) {
            const double v = x[begin + w * window + i];
            sum += v * v;
        }
        levels.push_back(to_db(sum / static_cast<double>(window)));
    }
    return levels;
}

int64_t align(const std::vector<float> &reference, const std::vector<float> &port, int rate, int64_t search,
              double *correlation) {
    /* Coarse: 10 ms RMS envelopes every millisecond. */
    const size_t hop = static_cast<size_t>(std::max(1, rate / 1000));
    const size_t window = hop * 10;
    const std::vector<double> er = rms_envelope(reference, window, hop);
    const std::vector<double> ep = rms_envelope(port, window, hop);
    const int64_t search_hops = search / static_cast<int64_t>(hop);
    int64_t best_lag = 0;
    double best = -3.0;
    for (int64_t lag = -search_hops; lag <= search_hops; lag++) {
        const double c = correlation_at(er, ep, lag);
        if (c > best + 1e-12) {
            best = c;
            best_lag = lag;
        }
    }
    if (correlation)
        *correlation = best < 0 ? 0 : best;
    int64_t lag = best_lag * static_cast<int64_t>(hop);

    /* Fine: the signals themselves within 5 ms of the coarse lag, over at most ten seconds. The
     * envelope's peak lies between the lags of two groups of events when only some of them are
     * late, and the waveform finds the lag of the larger group. */
    const int64_t nr = static_cast<int64_t>(reference.size()), np = static_cast<int64_t>(port.size());
    const int64_t fine_search = 5 * static_cast<int64_t>(hop);
    int64_t fine_lag = lag;
    double fine_best = 0;
    for (int64_t l = lag - fine_search; l <= lag + fine_search; l++) {
        const int64_t begin = std::max<int64_t>(0, -l);
        const int64_t end = std::min<int64_t>({nr, np - l, begin + static_cast<int64_t>(rate) * 10});
        if (end - begin < 16)
            continue;
        double sab = 0, saa = 0, sbb = 0;
        for (int64_t i = begin; i < end; i++) {
            const double a = reference[static_cast<size_t>(i)], b = port[static_cast<size_t>(i + l)];
            sab += a * b;
            saa += a * a;
            sbb += b * b;
        }
        const double c = (saa > 0 && sbb > 0) ? sab / std::sqrt(saa * sbb) : 0;
        if (c > fine_best + 1e-12) {
            fine_best = c;
            fine_lag = l;
        }
    }
    /* A noise-like signal has no clear peak: keep the envelope's lag then. */
    return fine_best >= 0.3 ? fine_lag : lag;
}

std::vector<Band> third_octave_levels(const std::vector<float> &x, size_t begin, size_t count, int rate, double low_hz,
                                      double high_hz) {
    const size_t n = 8192;
    const std::vector<double> w = hann(n);
    double w2 = 0;
    for (double v : w)
        w2 += v * v;
    std::vector<double> power(n / 2 + 1, 0.0);
    int frames = 0;
    std::vector<std::complex<double>> a(n);
    /* Welch's method with half-overlapping frames. A span shorter than one frame is zero-padded. */
    for (size_t start = 0; start == 0 || start + n <= count; start += n / 2) {
        for (size_t i = 0; i < n; i++) {
            const double v = start + i < count ? static_cast<double>(x[begin + start + i]) : 0.0;
            a[i] = std::complex<double>(v * w[i], 0.0);
        }
        fft(a);
        for (size_t k = 0; k <= n / 2; k++)
            power[k] += std::norm(a[k]);
        frames++;
        if (count < n)
            break;
    }
    std::vector<Band> bands;
    /* Nominal third-octave centres of the base-ten series: 1000 * 10^(i / 10). */
    for (int i = -30; i <= 20; i++) {
        const double centre = 1000.0 * std::pow(10.0, i / 10.0);
        if (centre < low_hz * 0.99 || centre > high_hz * 1.01)
            continue;
        const double lo = centre * std::pow(10.0, -0.05), hi = centre * std::pow(10.0, 0.05);
        double sum = 0;
        for (size_t k = 1; k < n / 2; k++) {
            const double f = static_cast<double>(k) * rate / static_cast<double>(n);
            if (f >= lo && f < hi)
                sum += power[k];
        }
        /* One-sided mean-square power of the band. */
        const double mean_square = frames ? 2.0 * sum / (static_cast<double>(frames) * static_cast<double>(n) * w2) : 0;
        Band b;
        b.centre_hz = centre;
        b.reference_db = to_db(mean_square);
        bands.push_back(b);
    }
    return bands;
}

std::vector<double> onsets(const std::vector<float> &x, size_t begin, size_t count, int rate) {
    std::vector<double> result;
    onsets_with_candidates(x, begin, count, rate, true, &result, nullptr);
    return result;
}

void onsets_with_candidates(const std::vector<float> &x, size_t begin, size_t count, int rate, bool hysteresis,
                            std::vector<double> *onsets_out, std::vector<double> *candidates) {
    /* Log-magnitude spectral flux: 10 ms Hann frames every millisecond, compared with the frame
     * 5 ms before, positive changes only. */
    const size_t hop = static_cast<size_t>(std::max(1, rate / 1000));
    const size_t frame = hop * 10, n = 512 < frame ? 1024 : 512;
    const size_t lag = 5;
    const std::vector<double> w = hann(frame);
    double wsum = 0;
    for (double v : w)
        wsum += v;
    std::vector<std::vector<float>> spectra;
    std::vector<double> level;
    std::vector<std::complex<double>> a(n);
    for (size_t start = 0; start + frame <= count; start += hop) {
        double energy = 0;
        for (size_t i = 0; i < n; i++) {
            const double v = i < frame ? static_cast<double>(x[begin + start + i]) : 0.0;
            if (i < frame)
                energy += v * v;
            a[i] = std::complex<double>(i < frame ? v * w[i] : 0.0, 0.0);
        }
        fft(a);
        std::vector<float> m(n / 2);
        for (size_t k = 0; k < n / 2; k++)
            m[k] = static_cast<float>(std::log1p(100.0 * std::abs(a[k]) * 2.0 / wsum));
        spectra.push_back(std::move(m));
        level.push_back(to_db(energy / static_cast<double>(frame)));
    }
    const size_t frames = spectra.size();
    std::vector<double> flux(frames, 0.0);
    for (size_t t = lag; t < frames; t++) {
        double sum = 0;
        for (size_t k = 0; k < n / 2; k++) {
            const double d = spectra[t][k] - spectra[t - lag][k];
            if (d > 0)
                sum += d;
        }
        flux[t] = sum;
    }
    std::vector<double> sorted = flux;
    const double p99 = percentile(sorted, 0.99);
    const double delta = 0.1 * p99;
    std::vector<double> result, weak;
    const size_t pre = 20, post = 20, mean_span = 50, gap = 30;
    /* The candidates' share of the margin, and the rise a peak needs, as shares of delta. */
    const double low_share = 0.5, min_rise = 0.25;
    const size_t local_span = 3;
    size_t last = 0;
    bool any = false;
    for (size_t t = lag; t < frames; t++) {
        if (flux[t] <= 0 || level[t] < -50.0)
            continue;
        /* An onset is the largest flux within 20 ms on each side. A candidate needs only to be
         * the largest within 3 ms: of two close peaks of one note, the one a few LSB lower in a
         * recording is still found there. */
        bool peak = true, local = true;
        for (size_t k = t > pre ? t - pre : 0; k <= std::min(frames - 1, t + post) && local; k++) {
            if (k != t && (flux[k] > flux[t] || (flux[k] == flux[t] && k < t))) {
                peak = false;
                local = local && (k + local_span < t || k > t + local_span);
            }
        }
        if (!peak && !(hysteresis && local))
            continue;
        double mean = 0;
        size_t m = 0;
        for (size_t k = t > mean_span ? t - mean_span : 0; k <= std::min(frames - 1, t + mean_span); k++, m++)
            mean += flux[k];
        mean /= static_cast<double>(m);
        const double time = static_cast<double>(t * hop + frame / 2) / rate;
        if (hysteresis) {
            double lowest = flux[t];
            for (size_t k = t > pre ? t - pre : 0; k < t; k++)
                lowest = std::min(lowest, flux[k]);
            if (flux[t] - lowest < min_rise * delta)
                continue;
        }
        if (!peak || flux[t] < mean + delta) {
            if (hysteresis && flux[t] >= mean + low_share * delta)
                weak.push_back(time);
            continue;
        }
        if (any && t - last < gap) {
            if (hysteresis)
                weak.push_back(time);
            continue;
        }
        result.push_back(time);
        last = t;
        any = true;
    }
    if (onsets_out)
        *onsets_out = std::move(result);
    if (candidates)
        *candidates = std::move(weak);
}

bool compare(const Sound &reference, const Sound &port, const Thresholds &t, Result *out, std::string *error) {
    auto fail = [&](const char *message) {
        if (error)
            *error = message;
        return false;
    };
    if (reference.rate != port.rate || reference.rate <= 0)
        return fail("the two recordings have different sample rates");
    if (reference.frames() == 0 || port.frames() == 0)
        return fail("a recording is empty");
    Result r;
    r.rate = reference.rate;
    r.reference_seconds = static_cast<double>(reference.frames()) / r.rate;
    r.port_seconds = static_cast<double>(port.frames()) / r.rate;
    const std::vector<float> mr = mono(reference), mp = mono(port);
    r.lag_samples = align(mr, mp, r.rate, static_cast<int64_t>(t.align_search_ms * r.rate / 1000.0), &r.correlation);
    const int64_t nr = static_cast<int64_t>(reference.frames()), np = static_cast<int64_t>(port.frames());
    const int64_t ref_begin = std::max<int64_t>(0, -r.lag_samples);
    const int64_t ref_end = std::min<int64_t>(nr, np - r.lag_samples);
    if (ref_end - ref_begin < r.rate / 10)
        return fail("the aligned recordings overlap by less than 100 ms");
    const size_t count = static_cast<size_t>(ref_end - ref_begin);
    r.compared_seconds = static_cast<double>(count) / r.rate;
    const int channels = std::max(reference.channels, port.channels);
    r.envelope_pass = r.spectrum_pass = r.timing_pass = true;
    for (int c = 0; c < channels; c++) {
        const std::vector<float> &a = reference.channels == channels ? reference.samples[static_cast<size_t>(c)] : mr;
        const std::vector<float> &b = port.channels == channels ? port.samples[static_cast<size_t>(c)] : mp;
        r.channels.push_back(compare_channel(a, b, static_cast<size_t>(ref_begin),
                                             static_cast<size_t>(ref_begin + r.lag_samples), count, r.rate, t));
        r.envelope_pass = r.envelope_pass && r.channels.back().envelope_pass;
        r.spectrum_pass = r.spectrum_pass && r.channels.back().spectrum_pass;
        r.timing_pass = r.timing_pass && r.channels.back().timing_pass;
    }
    r.pass = r.envelope_pass && r.spectrum_pass && r.timing_pass;
    *out = r;
    return true;
}

std::string format_text(const std::string &item, const Result &r, const Thresholds &t) {
    std::string s;
    char line[512];
    std::snprintf(line, sizeof(line), "%s%s%s\n", item.empty() ? "" : item.c_str(), item.empty() ? "" : ": ",
                  r.pass ? "PASS" : "FAIL");
    s += line;
    std::snprintf(line, sizeof(line),
                  "  alignment: port %+.2f ms (%lld samples), envelope correlation %.3f, compared %.2f s of %.2f s "
                  "(reference) and %.2f s (port)\n",
                  1000.0 * static_cast<double>(r.lag_samples) / r.rate, static_cast<long long>(r.lag_samples),
                  r.correlation, r.compared_seconds, r.reference_seconds, r.port_seconds);
    s += line;
    static const char *names[2] = {"left", "right"};
    for (size_t c = 0; c < r.channels.size(); c++) {
        const ChannelResult &ch = r.channels[c];
        const char *name = r.channels.size() == 1 ? "mono" : names[c];
        std::snprintf(line, sizeof(line), "  %s: level %.1f dB (reference) %.1f dB (port)\n", name, ch.reference_rms_db,
                      ch.port_rms_db);
        s += line;
        std::snprintf(line, sizeof(line),
                      "    envelope %s: %.1f%% of %d windows within %.1f dB (need %.0f%%), mean difference %+.2f dB, "
                      "95th percentile %.2f dB\n",
                      ch.envelope_pass ? "pass" : "FAIL", 100.0 * ch.share_within, ch.counted_windows,
                      t.envelope_tolerance_db, 100.0 * t.envelope_share, ch.mean_difference_db,
                      ch.p95_abs_difference_db);
        s += line;
        std::snprintf(
            line, sizeof(line), "    spectrum %s: largest band difference %.2f dB at %.0f Hz (limit %.1f dB)\n",
            ch.spectrum_pass ? "pass" : "FAIL", ch.max_band_difference_db, ch.max_band_centre_hz, t.band_tolerance_db);
        s += line;
        std::string bands = "     ";
        for (const Band &b : ch.bands) {
            if (!b.counted)
                std::snprintf(line, sizeof(line), " %.0f:-", b.centre_hz);
            else
                std::snprintf(line, sizeof(line), " %.0f:%+.1f", b.centre_hz, b.port_db - b.reference_db);
            bands += line;
        }
        s += bands + "\n";
        std::snprintf(line, sizeof(line),
                      "    timing %s: %d onsets (reference) %d (port), %d paired, %d within %.0f ms, largest offset "
                      "%+.1f ms, median %.1f ms\n",
                      ch.timing_pass ? "pass" : "FAIL", ch.reference_onsets, ch.port_onsets, ch.matched_onsets,
                      ch.onsets_within, t.onset_tolerance_ms, ch.max_onset_offset_ms, ch.median_onset_offset_ms);
        s += line;
    }
    return s;
}

std::string format_json(const std::string &item, const Result &r, const Thresholds &t) {
    std::string s = "{";
    s += "\"item\": " + json_string(item) + ", ";
    json_bool(s, "pass", r.pass);
    json_bool(s, "envelope_pass", r.envelope_pass);
    json_bool(s, "spectrum_pass", r.spectrum_pass);
    json_bool(s, "timing_pass", r.timing_pass);
    json_int(s, "rate", r.rate);
    json_int(s, "lag_samples", r.lag_samples);
    json_number(s, "lag_ms", 1000.0 * static_cast<double>(r.lag_samples) / r.rate);
    json_number(s, "correlation", r.correlation);
    json_number(s, "reference_seconds", r.reference_seconds);
    json_number(s, "port_seconds", r.port_seconds);
    json_number(s, "compared_seconds", r.compared_seconds);
    s += "\"thresholds\": {";
    json_number(s, "envelope_tolerance_db", t.envelope_tolerance_db);
    json_number(s, "envelope_share", t.envelope_share);
    json_number(s, "envelope_floor_db", t.envelope_floor_db);
    json_number(s, "band_tolerance_db", t.band_tolerance_db);
    json_number(s, "onset_tolerance_ms", t.onset_tolerance_ms, false);
    s += "}, \"channels\": [";
    for (size_t c = 0; c < r.channels.size(); c++) {
        const ChannelResult &ch = r.channels[c];
        s += c ? ", {" : "{";
        json_number(s, "reference_rms_db", ch.reference_rms_db);
        json_number(s, "port_rms_db", ch.port_rms_db);
        json_bool(s, "envelope_pass", ch.envelope_pass);
        json_int(s, "windows", ch.windows);
        json_int(s, "counted_windows", ch.counted_windows);
        json_number(s, "share_within", ch.share_within);
        json_number(s, "mean_difference_db", ch.mean_difference_db);
        json_number(s, "p95_abs_difference_db", ch.p95_abs_difference_db);
        json_bool(s, "spectrum_pass", ch.spectrum_pass);
        json_number(s, "max_band_difference_db", ch.max_band_difference_db);
        json_number(s, "max_band_centre_hz", ch.max_band_centre_hz);
        s += "\"bands\": [";
        for (size_t i = 0; i < ch.bands.size(); i++) {
            const Band &b = ch.bands[i];
            s += i ? ", {" : "{";
            json_number(s, "centre_hz", b.centre_hz);
            json_number(s, "reference_db", b.reference_db);
            json_number(s, "port_db", b.port_db);
            json_bool(s, "counted", b.counted, false);
            s += "}";
        }
        s += "], ";
        json_bool(s, "timing_pass", ch.timing_pass);
        json_int(s, "reference_onsets", ch.reference_onsets);
        json_int(s, "port_onsets", ch.port_onsets);
        json_int(s, "matched_onsets", ch.matched_onsets);
        json_int(s, "onsets_within", ch.onsets_within);
        json_number(s, "max_onset_offset_ms", ch.max_onset_offset_ms);
        json_number(s, "median_onset_offset_ms", ch.median_onset_offset_ms, false);
        s += "}";
    }
    s += "]}\n";
    return s;
}

} // namespace audcmp
