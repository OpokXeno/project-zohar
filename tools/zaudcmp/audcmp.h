/* Sound comparison for reference recordings: the audio metric of the validation rules.
 *
 * Two recordings of one test item, a reference and the port's, are aligned and compared with
 * three measures:
 *   envelope  the level of each signal in 10 ms windows, in dB below full scale. A window counts
 *             when either signal is above -50 dB in it. Pass when the levels differ by at most
 *             1.5 dB in at least 95% of the counted windows.
 *   spectrum  the long-term power spectrum of each signal summed into third-octave bands with
 *             the nominal centres 100 Hz to 16 kHz. A band counts when either signal has a level
 *             in it no more than 60 dB below that signal's loudest band and above -90 dB. Pass
 *             when every counted band differs by at most 2 dB.
 *   timing    note onsets found in each signal (spectral flux), each reference onset paired
 *             with the nearest port onset within 50 ms. Pass when every paired onset is within
 *             5 ms and at least 90% of the reference onsets have a partner. With no onset in
 *             the reference the measure passes when the port has none either.
 *             The detector keeps the peaks that pass its threshold (onsets) and, as partners
 *             only, the peaks that pass half of it or that the 30 ms gap after an onset left
 *             out (candidates): a peak a few LSB below the threshold in one recording is then
 *             still found where the other recording has it, instead of the next peak of the
 *             note standing in for it 20 to 30 ms later. A peak must also rise above the lowest
 *             flux of the 20 ms before it by a quarter of the threshold's margin. Pairs are
 *             mutual nearest neighbours: a reference onset and the nearest port onset or
 *             candidate, whose nearest reference onset or candidate is that onset.
 * Alignment comes first: the port recording is shifted by the lag that maximises the
 * cross-correlation of the two level envelopes (1 ms steps within a search window), refined to
 * the sample by the cross-correlation of the signals within 1 ms of that lag. All measures then
 * run over the span both recordings cover. The timing measure therefore sees drift and tempo
 * errors, not a constant start offset.
 *
 * Stereo recordings are compared channel by channel and an item passes when both channels pass.
 * A mono recording is compared with the mean of the other recording's channels. */
#ifndef ZOHAR_AUDCMP_H
#define ZOHAR_AUDCMP_H

#include <cstdint>
#include <string>
#include <vector>

namespace audcmp {

struct Sound {
    int rate = 0;
    int channels = 0;
    std::vector<std::vector<float>> samples; /* per channel, full scale is 1.0 */
    size_t frames() const { return samples.empty() ? 0 : samples[0].size(); }
};

/* Reads a WAV file of 16-, 24- or 32-bit integer PCM or 32-bit float samples, one or two
 * channels. Returns false with a message in error when the file cannot be used. */
bool read_wav(const std::string &path, Sound *out, std::string *error);
bool parse_wav(const uint8_t *data, size_t size, Sound *out, std::string *error);

struct Thresholds {
    double window_ms = 10.0;          /* envelope window */
    double envelope_floor_db = -50.0; /* windows below this in both signals do not count */
    double envelope_tolerance_db = 1.5;
    double envelope_share = 0.95;
    double band_tolerance_db = 2.0;
    double band_low_hz = 100.0, band_high_hz = 16000.0;
    double band_range_db = 60.0; /* bands this far below the loudest band of both signals do not count */
    double band_floor_db = -90.0;
    double onset_tolerance_ms = 5.0;
    double onset_pair_ms = 50.0; /* an onset farther than this from every port onset is unmatched */
    double onset_matched_share = 0.9;
    bool onset_candidates = true; /* false: pairs of onsets alone, the detector before candidates */
    double align_search_ms = 2000.0; /* the port may start this much earlier or later */
};

struct Band {
    double centre_hz = 0;
    double reference_db = 0, port_db = 0;
    bool counted = false;
};

struct ChannelResult {
    /* envelope */
    int windows = 0, counted_windows = 0, windows_within = 0;
    double share_within = 0;
    double mean_difference_db = 0; /* port minus reference over the counted windows */
    double p95_abs_difference_db = 0;
    bool envelope_pass = false;
    /* spectrum */
    std::vector<Band> bands;
    double max_band_difference_db = 0;
    double max_band_centre_hz = 0;
    bool spectrum_pass = false;
    /* timing */
    int reference_onsets = 0, port_onsets = 0, matched_onsets = 0, onsets_within = 0;
    double max_onset_offset_ms = 0, median_onset_offset_ms = 0;
    bool timing_pass = false;
    /* levels */
    double reference_rms_db = 0, port_rms_db = 0;
};

struct Result {
    int rate = 0;
    int64_t lag_samples = 0; /* the port sample p is compared with the reference sample p - lag */
    double correlation = 0;  /* of the level envelopes at the chosen lag, 0 to 1 */
    double reference_seconds = 0, port_seconds = 0, compared_seconds = 0;
    std::vector<ChannelResult> channels;
    bool envelope_pass = false, spectrum_pass = false, timing_pass = false, pass = false;
};

/* Compares port against reference. Both must have the same rate. Returns false with a message
 * when they cannot be compared (different rates, no overlap). */
bool compare(const Sound &reference, const Sound &port, const Thresholds &thresholds, Result *out, std::string *error);

/* Building blocks, exposed for tests. */
/* Level in dB below full scale of each window of window samples (the last partial window is left out). */
std::vector<double> window_levels(const std::vector<float> &x, size_t begin, size_t count, size_t window);
/* The lag (in samples) that best aligns port with reference, searched within +-search samples. */
int64_t align(const std::vector<float> &reference, const std::vector<float> &port, int rate, int64_t search,
              double *correlation);
/* Third-octave band levels in dB of x[begin, begin + count). */
std::vector<Band> third_octave_levels(const std::vector<float> &x, size_t begin, size_t count, int rate, double low_hz,
                                      double high_hz);
/* Onset times in seconds from the start of x[begin, begin + count). */
std::vector<double> onsets(const std::vector<float> &x, size_t begin, size_t count, int rate);
/* The onsets and, in candidates (may be null), the weaker peaks kept as partners only, both in
 * seconds and in order. With hysteresis false there are no candidates and no rise rule: the
 * detector as it was before them. */
void onsets_with_candidates(const std::vector<float> &x, size_t begin, size_t count, int rate, bool hysteresis,
                            std::vector<double> *onsets_out, std::vector<double> *candidates);

/* Text and JSON forms of a result. item names the test item, empty for none. */
std::string format_text(const std::string &item, const Result &result, const Thresholds &thresholds);
std::string format_json(const std::string &item, const Result &result, const Thresholds &thresholds);

} // namespace audcmp

#endif
