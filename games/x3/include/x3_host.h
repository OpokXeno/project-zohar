/* The files of the development host.
 *
 * Some debug paths of the original read and wrote files on the computer the console was
 * developed on. There is no such host: every open fails, as it did on a console without one,
 * and the code that asked goes on as it did then. */
#ifndef X3_HOST_H
#define X3_HOST_H

static inline int x3_host_open(const char *path, int flags, ...) {
    (void)path;
    (void)flags;
    return -1;
}

static inline int x3_host_close(int descriptor) {
    (void)descriptor;
    return -1;
}

static inline int x3_host_read(int descriptor, void *buffer, int bytes) {
    (void)descriptor;
    (void)buffer;
    (void)bytes;
    return -1;
}

static inline int x3_host_write(int descriptor, const void *buffer, int bytes) {
    (void)descriptor;
    (void)buffer;
    (void)bytes;
    return -1;
}

static inline int x3_host_lseek(int descriptor, int offset, int whence) {
    (void)descriptor;
    (void)offset;
    (void)whence;
    return -1;
}

#endif
