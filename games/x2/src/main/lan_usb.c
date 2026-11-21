#include "common.h"

/*
 * The development link.
 *
 * The original could bring up a network adapter on the console (through the USB port or the
 * network adapter slot), connect to a program on the development computer and ask it for a
 * file's size (SIZE), read a file (GET), write one (PUT, SEND) or receive a limited part of
 * one (RECV). It was a debugging path: the game's own data came from the disc.
 *
 * There is no adapter and no such computer here. The bring-up (UsbInit) leaves the link down,
 * so every connection fails to open, as it did on a console without an adapter, and each
 * request returns what the original returned when its connection did not open. The host name
 * and port that a caller sets are still kept and handed back. No file of the port calls these
 * functions.
 */

#define LAN_HOST_NAME_SIZE 16

static char lanHostName[LAN_HOST_NAME_SIZE];
static int lanHostPort;
static int lanHostConfigured;

/* The original opened a connection to the host: a handle, or -1 when it did not open. Here it
 * never opens. */
int x2_LanOpen(void) {
    return -1;
}

/* Sent the CLOSE verb, then closed the handle: there is no handle. */
void x2_LanClose(int handle) {
    (void)handle;
}

/* The original received `size` bytes of the host's answer into `buffer`: there is no
 * connection, nothing arrives. */
int x2_LanReceive(int handle, void *buffer, int size, void (*progressHook)(void)) {
    (void)handle;
    (void)buffer;
    (void)size;
    (void)progressHook;
    return 0;
}

/* SIZE: the size the host reports for `path`, or -1 when no connection opens (always). */
int x2_UsbGetFileSize(const char *path) {
    (void)path;
    return -1;
}

/* GET: reads the host's file into `buffer` and returns its size, or -1 when no connection
 * opens (always). */
int x2_UsbReadFile(const char *path, void *buffer) {
    (void)path;
    (void)buffer;
    return -1;
}

/* PUT: sent `size` bytes to the host's file. With no connection the original sent nothing and
 * returned `size` all the same; so does this. */
int x2_UsbWrite(const char *path, void *buffer, int size) {
    (void)path;
    (void)buffer;
    return size;
}

/* SEND: the PUT protocol with another verb; the same result. */
int x2_UsbSend(const char *path, void *buffer, int size) {
    (void)path;
    (void)buffer;
    return size;
}

/* RECV: received at most `maxBytes` of the host's file and returned its size. With no
 * connection the original returned a value it had not set; here it is -1, as for the reads. */
int x2_UsbRecv(const char *path, void *buffer, int maxBytes) {
    (void)path;
    (void)buffer;
    (void)maxBytes;
    return -1;
}

/* The state of the link: zero until the bring-up completed, which it never does here. */
int x2_UsbGetInitState(void) {
    return 0;
}

/* The local address of the link and its device: there is no link, so the original's answer for
 * a link that is not up, zero, with nothing stored. */
int x2_UsbGetLocalAddress(char *name, int *device) {
    (void)name;
    (void)device;
    return 0;
}

/* Stores the host name and its port and marks the host configured; a name of 16 or more
 * characters is refused. */
int x2_UsbSetHost(const char *name, int port) {
    size_t length = strlen(name);

    if (length >= LAN_HOST_NAME_SIZE) {
        return -1;
    }
    memcpy(lanHostName, name, length + 1);
    lanHostPort = port;
    lanHostConfigured = 1;
    return 0;
}

/* Returns the configured flag; when it is set, copies the host name and its port out. */
int x2_UsbGetHost(char *name, int *port) {
    if (lanHostConfigured != 0) {
        memcpy(name, lanHostName, strlen(lanHostName) + 1);
        *port = lanHostPort;
    } else {
        name[0] = '\0';
        *port = 0;
    }
    return lanHostConfigured;
}

/* The original loaded the adapter's driver modules and started the network stack, once, and
 * kept the status handler for its progress texts. With no adapter it does none of it: the
 * link stays down and the handler is never called. Always returns 0, as the original did
 * also when it did nothing. */
int x2_UsbInit(void (*statusHandler)(void), int device) {
    (void)statusHandler;
    (void)device;
    return 0;
}
