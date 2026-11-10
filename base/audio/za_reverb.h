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
 * per side over one circular work buffer. It runs at half the output rate. */
class Reverb {
  public:
    /* Selects a room. Clears the work buffer when type, delay or feedback change. */
    void configure(int type, int delay, int feedback);
    void set_enabled(bool enabled) { enabled_ = enabled; }
    int type() const { return type_; }
    /* One output frame at 48 kHz. in_* is the reverb send, out_* the reverb output before the depth. */
    void frame(int32_t in_left, int32_t in_right, int32_t *out_left, int32_t *out_right);

  private:
    struct Side {
        uint32_t same, same_source, diff, diff_source; /* reflection write taps and their feedback sources */
        uint32_t comb[4];
        uint32_t apf1, apf2;
        int32_t input_gain;
    };
    void step(int32_t in_left, int32_t in_right);
    int32_t read(uint32_t offset) const;
    void write(uint32_t offset, int32_t value);
    int32_t side_step(const Side &s, int32_t in);

    int type_ = 0, delay_ = 0, feedback_ = 0;
    bool enabled_ = false;
    std::vector<int16_t> buffer_;
    uint32_t position_ = 0;
    uint32_t apf1_delay_ = 0, apf2_delay_ = 0;
    int32_t iir_ = 0, wall_ = 0, apf1_gain_ = 0, apf2_gain_ = 0;
    int32_t comb_gain_[4] = {0, 0, 0, 0};
    Side left_{}, right_{};
    /* Rate conversion state. */
    bool odd_ = false;
    int32_t held_in_[2] = {0, 0};
    int32_t older_out_[2] = {0, 0}, newer_out_[2] = {0, 0};
};

} // namespace za

#endif
