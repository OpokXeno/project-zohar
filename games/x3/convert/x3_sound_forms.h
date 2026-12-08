/* Episode III's editable forms of sound (zgame.h, ZGameModding export_forms and import_forms): the
 * samples of the DTPK banks and the ADX streams as WAV files.
 *
 *   a bank file (snd\dat\*.dap: one DTPK bank, or a list of banks the game installs into consecutive slots)
 *       <path>.edit/NN.wav       sample NN of a single bank, mono, at the rate of its record
 *       <path>.edit/eE-NN.wav    sample NN of entry E of a bank list
 *       <path>.edit/index.txt    each sample: rate, loop, room in sound memory and the tones and keys that play it
 *   an ADX stream (snd\adx\*.adx)
 *       <path>.edit/sound.wav    every channel, at the stream's rate, with its loop
 *
 * The cue lists and event streams of the banks hold notes, not sound, and have no form. The sound of the movies is
 * part of the movie files and has none either. */
#ifndef ZOHAR_X3_SOUND_FORMS_H
#define ZOHAR_X3_SOUND_FORMS_H

#include "zohar/zfs.h"
#include "zohar/zgame.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace x3 {

using SoundFormWriter = std::function<void(const std::string &name, const std::vector<uint8_t> &data)>;

/* Writes the forms of a game path whose bytes are data. Returns the number of files, 0 when the path holds no
 * sound, or a negative ZError with the reason in error. */
int sound_export_forms(const std::string &path, const uint8_t *data, size_t size, const SoundFormWriter &form,
                       std::string &error);
/* Builds the path's bytes from its sound forms. Z_OK with the bytes in out (the original bytes when no form
 * changed), Z_ERROR_UNSUPPORTED when none of the forms is a sound form of the path, or another ZError with the
 * reason, which names the form, in error. */
int sound_import_forms(const std::string &path, const uint8_t *data, size_t size, const ZGameFormFile *forms, int count,
                       std::vector<uint8_t> &out, std::string &error);

/* The samples of an ADX stream, interleaved, as the stream player decodes them: up to the count its header states
 * or its end mark. False with the reason. */
bool adx_decode_stream(const uint8_t *data, size_t size, std::vector<int16_t> &samples, int &channels, uint32_t &rate,
                       std::string &error);

} // namespace x3

#endif
