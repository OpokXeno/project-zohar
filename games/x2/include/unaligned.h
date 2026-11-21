#ifndef UNALIGNED_H
#define UNALIGNED_H

#include <string.h>

/*
 * The copy of a 32-bit word between two addresses of any alignment. The script machine of ov01
 * (sb_vm.c, sb_natives.c) copies the 32-bit operands of its code stream with it: the stream is
 * made of 16-bit words, so an operand can sit at an odd halfword.
 *
 *   UnalignedWordCopy(d, s)  copies the 4 bytes at s to d
 */
#define UnalignedWordCopy(destination, source) memcpy((destination), (source), 4)

#endif
