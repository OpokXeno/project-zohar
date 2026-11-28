/* Episode I's editable forms of sound (zgame.h, ZGameModding export_forms and import_forms): the
 * samples of the wave banks and the voice streams as WAV files.
 *
 *   a wave bank (a file or a member that starts with "swdm": data\sound\sed\*.SWD, the banks of the
 *   music, the banks in the scene archives)
 *       <path>.edit/NN.wav            sample NN, mono, at the rate that plays it unchanged at middle C
 *       <path>.edit/index.txt         each sample: rate, loop, name and the programs that play it
 *   a battle sound container (data\yamamoto\snd\sed\*.bin): effect data and wave banks in turn
 *       <path>.edit/bankK/NN.wav      sample NN of the container's wave bank K (from 0)
 *       <path>.edit/index.txt
 *   a voice stream (data\sound\vda\*.vdm mono, *.vds stereo, data\yajima\gameover.vds)
 *       <path>.edit/sound.wav         at 48000 Hz
 *
 * The sequences (.SMD music scores, .SED effect data) hold notes, not sound, and have no form. The
 * sound of the movies is part of the movie files and has none either. docs/x1/sound.md describes the
 * forms, what an import accepts and what it refuses. */
#ifndef ZOHAR_X1_SOUND_FORMS_H
#define ZOHAR_X1_SOUND_FORMS_H

#include "zohar/zfs.h"
#include "zohar/zgame.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace x1 {

using SoundFormWriter = std::function<void(const std::string &name, const std::vector<uint8_t> &data)>;

/* Writes the forms of a game path whose bytes are data: the number of files, 0 when the path holds
 * no sound, or a negative ZError with the reason in error. */
int sound_export_forms(const std::string &path, const uint8_t *data, size_t size, const SoundFormWriter &form,
                       std::string &error);
/* Builds the path's bytes from the forms that are sound forms. Z_OK with the bytes in out (the
 * original bytes when no form changed), Z_ERROR_UNSUPPORTED when none of the forms is a sound form of
 * the path, or another ZError with the reason, which names the form, in error. */
int sound_import_forms(const std::string &path, const uint8_t *data, size_t size, const ZGameFormFile *forms, int count,
                       std::vector<uint8_t> &out, std::string &error);

/* The bytes of sound memory the game gives the wave banks that load at an address: the largest bank
 * of the game at that address (docs/x1/sound.md). 0 for an address no bank of the game uses. */
uint32_t sound_bank_room(uint32_t address);

/* The wave banks of a file or member (one for a wave bank, those of a battle sound container), for
 * the checks: the address each loads at and the bytes of sample data it holds. */
struct SoundBankUse {
    uint32_t address = 0;
    uint32_t bytes = 0;
};
std::vector<SoundBankUse> sound_banks_of(const std::string &path, const uint8_t *data, size_t size);

} // namespace x1

#endif
