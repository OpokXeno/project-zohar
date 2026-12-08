/* Episode III's editable form of a movie (zgame.h, ZGameModding.export_forms): "<path>.edit/movie.mkv".
 *
 * A story movie (an .sfd file, an MPEG-1 system stream) becomes Matroska with its MPEG-1 video copied
 * as it is and its ADX sound (stream 0xC0, the one moviePlayer.c plays) decoded to 16-bit stereo and
 * written as FLAC. A picture stream movie (the signature "ipum", x3_movie.c) has no form Matroska can
 * carry: its pictures are decoded and written again without loss in FFV1, one for each frame of two
 * fields. Both players take the form in place of the movie through zv_movie_form, and the export
 * checks that the file it wrote gives back the packets, the pictures and the sound it was made from.
 * The form is the same as Episode II's (x2_movie_form.cpp). */
#ifndef ZOHAR_X3_MOVIE_FORM_H
#define ZOHAR_X3_MOVIE_FORM_H

#include "zohar/zgame.h"

#include <cstddef>
#include <string>

namespace x3 {

/* The form of a movie: 1 with the form given, 0 when the file is no movie, or a ZError with the reason. */
int export_movie_form(ZfsSystem *files, const char *path, const void *data, size_t size,
                      void (*form)(void *user, const char *name, const void *data, size_t size), void *user,
                      std::string &why);
/* Checks a movie's form: Z_OK when it plays, Z_ERROR_UNSUPPORTED when no form is a movie form or the
 * file is no movie, or a ZError with the reason. The form itself goes into the mod: the players read it. */
int import_movie_form(const char *path, const void *data, size_t size, const ZGameFormFile *forms, int count,
                      std::string &why);

} // namespace x3

#endif
