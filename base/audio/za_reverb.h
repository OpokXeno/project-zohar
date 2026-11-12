/* Internal: the reverb unit of one core of the voice bank. */
#ifndef ZOHAR_ZA_REVERB_H
#define ZOHAR_ZA_REVERB_H

#include <cstdint>
#include <vector>

namespace za {

inline int32_t clamp16(int32_t v) {
    return v < -32768 ? -32768 : (v > 32767 ? 32767 : v);
}

/* A network of four reflection filters, four comb taps and two all-pass filters
 * per side over one circular work buffer. It runs at half the output rate, 24 kHz, with the
 * room's positions as they are in samples of that rate. Its input is brought down to 24 kHz
 * and its output back up to 48 kHz through the hardware's 39-tap half-band filter. */
class Reverb {
  public:
    /* Selects a room. Clears the work buffer when type, delay or feedback change. */
    void configure(int type, int delay, int feedback);
    void set_enabled(bool enabled);
    int type() const { return type_; }
    /* One output frame at 48 kHz. in_* is the reverb send, out_* the reverb output before the depth. */
    void frame(int32_t in_left, int32_t in_right, int32_t *out_left, int32_t *out_right);
    /* The settled shortcut (see frame) is on by default. Off, every frame runs the network. */
    void set_shortcut(bool on);
    /* Output frames given by the settled shortcut instead of the network so far. */
    uint64_t settled_frames() const { return settled_frames_; }

  private:
    struct Side {
        uint32_t same, same_source, diff, diff_source; /* reflection write taps and their feedback sources */
        uint32_t comb[4];
        uint32_t apf1, apf2;
        int32_t input_gain;
    };
    void step(int32_t in_left, int32_t in_right);
    int32_t downsample(int side) const;
    int32_t upsample_midpoint(int side) const;
    int32_t read(uint32_t offset) const;
    void write(uint32_t offset, int32_t value);
    int32_t side_step(const Side &s, int32_t in);

    int type_ = 0, delay_ = 0, feedback_ = 0;
    bool enabled_ = false;
    std::vector<int16_t> buffer_;
    uint32_t position_ = 0;
    uint32_t apf1_delay_ = 0, apf2_delay_ = 0;
    uint32_t apf1_back_ = 0, apf2_back_ = 0; /* the size less each delay: the offsets that look back */
    int32_t iir_ = 0, wall_ = 0, apf1_gain_ = 0, apf2_gain_ = 0;
    int32_t comb_gain_[4] = {0, 0, 0, 0};
    Side left_{}, right_{};
    /* Rate conversion state: the latest inputs at 48 kHz and the latest results at 24 kHz,
     * per side, in rings indexed by a running count. */
    static const int kInputHistory = 64, kOutputHistory = 32;
    bool odd_ = false;
    uint32_t input_count_ = 0, output_count_ = 0;
    int16_t input_[2][kInputHistory] = {};
    int16_t output_[2][kOutputHistory] = {};

    /* The settled shortcut. Once the input history is all zero and a whole turn of the work
     * buffer has passed without a write that changed a sample, every later turn reads the same
     * samples at the same positions and computes the same results, so the results of the last
     * turn are kept per position and given back until an input or the configuration changes. A
     * cleared buffer is such a state from the start. After a sound the network does not always
     * get there: its shifts round toward minus infinity, so values of -1 and -2 stay in the work
     * buffer, and in most rooms they keep moving from turn to turn and the network runs on. */
    void note_step(uint32_t at, int32_t middle_left, int32_t middle_right);
    bool shortcut_ = true;
    bool changed_ = false;         /* a write of the current step changed a sample of the work buffer */
    bool settled_ = false;         /* the results come from turn_ */
    bool cleared_ = false;         /* no sample of the work buffer has changed since configure */
    uint32_t silent_frames_ = 0;   /* input frames in a row that were zero, up to kInputHistory */
    uint32_t settled_steps_ = 0;   /* steps in a row with silent input history and no changed sample */
    uint32_t zero_results_ = 0;    /* latest results in a row that were zero on both sides, up to kOutputHistory */
    std::vector<int16_t> turn_;    /* per work buffer position: both results and both midpoints */
    uint64_t settled_frames_ = 0;
};

} // namespace za

#endif
