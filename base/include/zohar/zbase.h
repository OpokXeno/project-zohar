/* Common definitions of the base's public C interfaces. */
#ifndef ZOHAR_ZBASE_H
#define ZOHAR_ZBASE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
#define ZOHAR_EXTERN_C_BEGIN extern "C" {
#define ZOHAR_EXTERN_C_END }
#else
#define ZOHAR_EXTERN_C_BEGIN
#define ZOHAR_EXTERN_C_END
#endif

#if defined(__GNUC__) || defined(__clang__)
#define ZOHAR_PRINTF(format_index, first_arg) __attribute__((format(__printf__, format_index, first_arg)))
#else
#define ZOHAR_PRINTF(format_index, first_arg)
#endif

/* Error codes. Functions that return int return Z_OK or a negative ZError. */
typedef enum ZError {
    Z_OK = 0,
    Z_ERROR_GENERIC = -1,
    Z_ERROR_INVALID_ARGUMENT = -2,
    Z_ERROR_NOT_FOUND = -3,
    Z_ERROR_IO = -4,
    Z_ERROR_FORMAT = -5,
    Z_ERROR_OUT_OF_MEMORY = -6,
    Z_ERROR_UNSUPPORTED = -7,
    Z_ERROR_RANGE = -8,
    Z_ERROR_CORRUPT = -9,
    Z_ERROR_BUSY = -10
} ZError;

#endif
