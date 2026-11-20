#include "common.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/control_entry.h"

/* Host-link constants: chunk size of one transfer, timeouts in ms (-1 waits forever), and the byte
 * lengths of the command verbs sent to the host ("SIZE ", "GET ", "PUT ", "SEND ", "RECV ", "CLOSE"). */
static char netLocalAddressText[16];
static unsigned char netLocalAddress[16];
static char netHostName[16];
static unsigned char netContext[64];
static int netInetWorkArea;
static void (*netStatusHandler)(void);
static struct {
    int port;
    int unmodeled_04;
} netHostPort;

enum {
    LAN_CHUNK_SIZE = 0x4000,
    LAN_CONNECT_TIMEOUT = 5000,
    LAN_CLOSE_TIMEOUT = 1000,
    LAN_NO_TIMEOUT = -1,
    LAN_STATUS_X = 16,
    LAN_STATUS_Y = 16,
    LAN_VERB_SIZE_LEN = 5,
    LAN_VERB_GET_LEN = 4,
    LAN_VERB_PUT_LEN = 4,
    LAN_VERB_SEND_LEN = 5,
    LAN_VERB_RECV_LEN = 5,
    LAN_VERB_CLOSE_LEN = 6,
    LAN_SIZE_FIELD_BYTES = 4,
    NET_HOST_NAME_SIZE = 16
};

/* Network adapter that UsbInit brings up; netInitState holds the device plus one. */
enum {
    NET_DEVICE_USB = 0, /* usbd + an986 */
    NET_DEVICE_SMAP = 1 /* smap */
};

/* Connect request handed to sceInetCreate: the resolved host address and the port. */
typedef struct LanConnectRequest {
    int mode;       /* +0x00 */
    int reserved;   /* +0x04: -1 */
    int address[4]; /* +0x08: filled by sceInetName2Address from the host name */
    int port;       /* +0x18 */
    int unused[9];
} LanConnectRequest;

int sceInetClose(void *, int, int, int);
int sceInetSend(void *, int, int, const void *, int, int *, int);
extern const char x2_lanCloseErrorFormat[];
extern const char x2_lanCloseStatusText[];
extern const char x2_usbReadRequestStatusText[];
extern const char x2_usbReadSizeStatusText[];
extern const char x2_netCloseCommand[];
extern const char x2_netGetCommand[];
extern const char x2_netRecvCommand[];
extern const char x2_netSizeCommand[];
extern int x2_netInitState;
extern int x2_netHostConfigured;

/* Shows a step label through the debug font, then runs the status handler (netStatusHandler) when one is set. */
void x2_LanReportStatus(const char *message) {
    if (netStatusHandler != 0) {
        x2_xglFontDebugPrintf(LAN_STATUS_X, LAN_STATUS_Y, message);
        netStatusHandler();
    }
}

int sceInetRecv(void *, int, int, void *, int, int *, int);
int sceInetName2Address(void *, int, int, int *, char *, int, int);
int sceInetCreate(void *, int, LanConnectRequest *);
int sceInetOpen(void *, int, int, int);
extern const char x2_lanOpenSearchStatusText[];
extern const char x2_lanName2AddressFailedText[];
extern const char x2_lanOpenConnectStatusText[];
extern const char x2_lanInetCreateResultFormat[];
extern const char x2_lanOpenOpenStatusText[];
extern const char x2_lanInetOpenFailedFormat[];
extern const char x2_lanReceiveProgressFormat[];

int x2_LanOpen(void) {
    LanConnectRequest block;
    int handle;
    int result;

    x2_LanReportStatus(x2_lanOpenSearchStatusText);
    memset(&block, 0, sizeof(block));
    block.mode = 1;
    block.reserved = -1;
    if (sceInetName2Address(netContext, netInetWorkArea, 0, block.address, netHostName, -1, -1) != 0) {
        printf(x2_lanName2AddressFailedText);
    }
    block.port = netHostPort.port;
    x2_LanReportStatus(x2_lanOpenConnectStatusText);
    handle = sceInetCreate(netContext, netInetWorkArea, &block);
    if (handle <= 0) {
        printf(x2_lanInetCreateResultFormat, handle);
    }
    x2_LanReportStatus(x2_lanOpenOpenStatusText);
    result = sceInetOpen(netContext, netInetWorkArea, handle, LAN_CONNECT_TIMEOUT);
    if (result != 0) {
        printf(x2_lanInetOpenFailedFormat, result);
        sceInetClose(netContext, netInetWorkArea, handle, LAN_CLOSE_TIMEOUT);
        return -1;
    }
    return handle;
}

/* Closes the handle with a one second timeout; prints the error when the close fails. */
void x2_LanCloseHandle(int handle) {
    int status;

    status = sceInetClose(netContext, netInetWorkArea, handle, LAN_CLOSE_TIMEOUT);
    if (status < 0) {
        printf(x2_lanCloseErrorFormat, status);
    }
}

/* Sends the CLOSE verb, then closes the handle. */
void x2_LanClose(int handle) {
    int closeReply;

    x2_LanReportStatus(x2_lanCloseStatusText);
    closeReply = 0;
    sceInetSend(netContext, netInetWorkArea, handle, x2_netCloseCommand, LAN_VERB_CLOSE_LEN, &closeReply, LAN_NO_TIMEOUT);
    x2_LanCloseHandle(handle);
}

/* Receives the requested bytes in chunks of at most 0x4000, calling the optional hook after each chunk. */
int x2_LanReceive(int handle, void *buffer, int size, void (*progressHook)(void)) {
    unsigned int bytesLeft;
    int chunkSize;
    int recvStatus;
    int received;

    bytesLeft = size;
    while (bytesLeft != 0) {
        chunkSize = (bytesLeft <= LAN_CHUNK_SIZE) ? bytesLeft : LAN_CHUNK_SIZE;
        recvStatus = 0;
        received = sceInetRecv(netContext, netInetWorkArea, handle, buffer, chunkSize, &recvStatus, LAN_NO_TIMEOUT);
        bytesLeft -= received;
        if (buffer != 0) {
            buffer += received;
        }
        if (progressHook != 0) {
            x2_xglFontDebugPrintf(LAN_STATUS_X, LAN_STATUS_Y, x2_lanReceiveProgressFormat, buffer, bytesLeft, size, received);
            progressHook();
        }
    }
    return 0;
}

/* SIZE: sends the path and returns the size the host reports, or -1 when no connection opens. */
int x2_UsbGetFileSize(const char *path) {
    int hostFileSize;
    int handle;
    int sendStatus;

    hostFileSize = -1;
    handle = x2_LanOpen();
    if (handle > 0) {
        x2_LanReportStatus(x2_usbReadRequestStatusText);
        sendStatus = 0;
        sceInetSend(netContext, netInetWorkArea, handle, x2_netSizeCommand, LAN_VERB_SIZE_LEN, &sendStatus,
                    LAN_NO_TIMEOUT);
        sendStatus = 0;
        sceInetSend(netContext, netInetWorkArea, handle, path, strlen(path) + 1, &sendStatus, LAN_NO_TIMEOUT);
        x2_LanReportStatus(x2_usbReadSizeStatusText);
        x2_LanReceive(handle, &hostFileSize, LAN_SIZE_FIELD_BYTES, 0);
        x2_LanClose(handle);
    }
    return hostFileSize;
}

/* GET: sends the path, reads the file size, then receives the file into buffer. */
int x2_UsbReadFile(const char *path, void *buffer) {
    int sendStatus;
    int fileSize;
    int handle;

    fileSize = -1;
    handle = x2_LanOpen();
    if (handle > 0) {
        x2_LanReportStatus(x2_usbReadRequestStatusText);
        sendStatus = 0;
        sceInetSend(netContext, netInetWorkArea, handle, x2_netGetCommand, LAN_VERB_GET_LEN, &sendStatus, LAN_NO_TIMEOUT);
        sendStatus = 0;
        sceInetSend(netContext, netInetWorkArea, handle, path, strlen(path) + 1, &sendStatus, LAN_NO_TIMEOUT);
        x2_LanReportStatus(x2_usbReadSizeStatusText);
        x2_LanReceive(handle, &fileSize, LAN_SIZE_FIELD_BYTES, 0);
        x2_LanReceive(handle, buffer, fileSize, netStatusHandler);
        x2_LanClose(handle);
    }
    return fileSize;
}

extern const char x2_usbWriteProgressFormat[];
extern const char x2_netSendCommand[];
extern const char x2_netPutCommand[];
extern const char x2_usbWriteRequestStatusText[];
extern const char x2_usbWriteSizeStatusText[];

/* PUT: sends the path, the size and the body in chunks of at most 0x4000. */
int x2_UsbWrite(const char *path, void *buffer, int size) {
    char progressText[256];
    int sendStatus;
    int handle;
    int chunkSize;
    int sentBytes;
    unsigned int bytesLeft;
    void *cursor;

    handle = x2_LanOpen();
    if (handle > 0) {
        x2_LanReportStatus(x2_usbWriteRequestStatusText);
        sendStatus = 0;
        sceInetSend(netContext, netInetWorkArea, handle, x2_netPutCommand, LAN_VERB_PUT_LEN, &sendStatus, LAN_NO_TIMEOUT);
        cursor = buffer;
        sendStatus = 0;
        sceInetSend(netContext, netInetWorkArea, handle, path, strlen(path) + 1, &sendStatus, LAN_NO_TIMEOUT);
        x2_LanReportStatus(x2_usbWriteSizeStatusText);
        sendStatus = 0;
        sceInetSend(netContext, netInetWorkArea, handle, &size, LAN_SIZE_FIELD_BYTES, &sendStatus, LAN_NO_TIMEOUT);
        bytesLeft = size;
        while (bytesLeft != 0) {
            chunkSize = (bytesLeft <= LAN_CHUNK_SIZE) ? bytesLeft : LAN_CHUNK_SIZE;
            sendStatus = 0;
            sentBytes =
                sceInetSend(netContext, netInetWorkArea, handle, cursor, chunkSize, &sendStatus, LAN_NO_TIMEOUT);
            bytesLeft -= sentBytes;
            cursor += sentBytes;
            sprintf(progressText, x2_usbWriteProgressFormat, bytesLeft, size);
            x2_LanReportStatus(progressText);
        }
        x2_LanClose(handle);
    }
    return size;
}

/* SEND: the PUT protocol with the SEND verb. */
int x2_UsbSend(const char *path, void *buffer, int size) {
    char progressText[256];
    int sendStatus;
    int handle;
    int chunkSize;
    int sentBytes;
    unsigned int bytesLeft;
    void *cursor;

    handle = x2_LanOpen();
    if (handle > 0) {
        sendStatus = 0;
        sceInetSend(netContext, netInetWorkArea, handle, x2_netSendCommand, LAN_VERB_SEND_LEN, &sendStatus,
                    LAN_NO_TIMEOUT);
        sendStatus = 0;
        sceInetSend(netContext, netInetWorkArea, handle, path, strlen(path) + 1, &sendStatus, LAN_NO_TIMEOUT);
        sendStatus = 0;
        sceInetSend(netContext, netInetWorkArea, handle, &size, LAN_SIZE_FIELD_BYTES, &sendStatus, LAN_NO_TIMEOUT);
        bytesLeft = size;
        cursor = buffer;
        if (bytesLeft != 0) {
            do {
                chunkSize = (bytesLeft <= LAN_CHUNK_SIZE) ? bytesLeft : LAN_CHUNK_SIZE;
                sendStatus = 0;
                sentBytes =
                    sceInetSend(netContext, netInetWorkArea, handle, cursor, chunkSize, &sendStatus, LAN_NO_TIMEOUT);
                bytesLeft -= sentBytes;
                cursor += sentBytes;
                sprintf(progressText, x2_usbWriteProgressFormat, bytesLeft, size);
                x2_LanReportStatus(progressText);
            } while (bytesLeft != 0);
        }
        x2_LanClose(handle);
    }
    return size;
}

/* RECV: sends the path, then receives at most requested bytes into buffer and discards the rest. */
int x2_UsbRecv(const char *path, void *buffer, int maxBytes) {
    int sendStatus;
    int size;
    int excess;
    int handle;

    handle = x2_LanOpen();
    if (handle > 0) {
        sendStatus = 0;
        sceInetSend(netContext, netInetWorkArea, handle, x2_netRecvCommand, LAN_VERB_RECV_LEN, &sendStatus,
                    LAN_NO_TIMEOUT);
        sendStatus = 0;
        sceInetSend(netContext, netInetWorkArea, handle, path, strlen(path) + 1, &sendStatus, LAN_NO_TIMEOUT);
        x2_LanReceive(handle, &size, LAN_SIZE_FIELD_BYTES, 0);
        excess = size - maxBytes;
        if (maxBytes >= size) {
            excess = 0;
            maxBytes = size;
        }
        if (size > 0) {
            x2_LanReceive(handle, buffer, maxBytes, 0);
            if (excess > 0) {
                x2_LanReceive(handle, 0, excess, 0);
            }
        }
        x2_LanClose(handle);
    }
    return size;
}

/* Returns the initialization state: zero until UsbInit has completed. */
int x2_UsbGetInitState(void) {
    return x2_netInitState;
}

/* Once the network stack is initialized: copies the local address text (netLocalAddressText) into name, stores the
 * device (init state minus one) into device, and returns the word at offset 4 of the default block. */
int x2_UsbGetLocalAddress(char *name, int *device) {
    if (x2_netInitState == 0) {
        return 0;
    }
    if (name != 0) {
        strcpy(name, netLocalAddressText);
    }
    if (device != 0) {
        *device = x2_netInitState - 1;
    }
    return ((netLocalAddress[7] << 24) + (netLocalAddress[5] << 8)) + (netLocalAddress[4] + (netLocalAddress[6] << 16));
}

/* Stores the host name and its port and marks the host configured; a name of 16 or more characters is refused. */
int x2_UsbSetHost(const char *name, int port) {
    if (strlen(name) >= NET_HOST_NAME_SIZE) {
        return -1;
    }
    strcpy(netHostName, name);
    netHostPort.port = port;
    x2_netHostConfigured = 1;
    return 0;
}

/* Returns the configured flag; when it is set, copies the host name and its port out. */
int x2_UsbGetHost(char *name, int *port) {
    if (x2_netHostConfigured != 0) {
        strcpy(name, netHostName);
        *port = netHostPort.port;
    } else {
        name[0] = '\0';
        *port = 0;
    }
    return x2_netHostConfigured;
}

extern const char x2_inetModuleName[];
extern const char x2_netcnfModuleName[];
extern const char x2_inetctlModuleName[];
extern const char x2_usbdModuleName[];
extern const char x2_an986ModuleName[];
extern const char x2_smapModuleName[];
extern const char x2_msifrpcModuleName[];
extern const char x2_libnetModuleName[];
extern char x2_netcnfModuleArgs[];
extern char x2_inetctlUsbModuleArgs[];
extern char x2_inetctlSmapModuleArgs[];
extern const char x2_netRegHandlerFailedText[];
extern const char x2_netWaitGetAddrFailedText[];
extern const char x2_netInvalidAddrText[];
extern const char x2_netLocalAddressFormat[];
void sceSifInitRpc(unsigned int mode);
void sceEENetInit(int);
int sceInetInit(void *, int, int, int);
int sceInetRegisterEventHandler(void *, int);
int sceInetWaitGetAddress(void *, int, void *, int, void *, int);
int sceInetAddress2String(void *, int, const char *, int, void *);

/* Stores the status handler, loads the network IRX modules and starts the stack once. */
int x2_UsbInit(void (*statusHandler)(void), int device) {
    int linkReply[4];
    int netWorkBase;

    netStatusHandler = statusHandler;
    if (device < 0 || x2_netInitState != 0) {
        return 0;
    }
    x2_netInitState = 0;
    netWorkBase = ((int)x2_WorkEnd + 64) & -64;
    netInetWorkArea = netWorkBase;
    x2_WorkEnd = (u8 *)(netWorkBase + 0x8010);
    sceSifInitRpc(0);
    x2_xglCdSifLoadModule(x2_inetModuleName, 0);
    x2_xglCdSifLoadModule(x2_netcnfModuleName, x2_netcnfModuleArgs);
    if (device == NET_DEVICE_USB) {
        x2_xglCdSifLoadModule(x2_inetctlModuleName, x2_inetctlUsbModuleArgs);
        x2_xglCdSifLoadModule(x2_usbdModuleName, 0);
        x2_xglCdSifLoadModule(x2_an986ModuleName, 0);
    } else {
        x2_xglCdSifLoadModule(x2_inetctlModuleName, x2_inetctlSmapModuleArgs);
        x2_xglCdSifLoadModule(x2_smapModuleName, 0);
    }
    x2_xglCdSifLoadModule(x2_msifrpcModuleName, 0);
    x2_xglCdSifLoadModule(x2_libnetModuleName, 0);
    sceEENetInit(0);
    sceInetInit(netContext, 16448, 8192, 32);
    if (sceInetRegisterEventHandler(netContext, netInetWorkArea) < 0) {
        printf(x2_netRegHandlerFailedText);
    }
    memset(netLocalAddress, 0, 16);
    if (sceInetWaitGetAddress(netContext, netInetWorkArea, linkReply, 1, netLocalAddress, 2) < 0) {
        printf(x2_netWaitGetAddrFailedText);
    }
    if (sceInetAddress2String(netContext, netInetWorkArea, netLocalAddressText, 16, netLocalAddress) != 0) {
        printf(x2_netInvalidAddrText);
    }
    printf(x2_netLocalAddressFormat, netLocalAddressText);
    x2_netInitState = device + 1;
    return 0;
}

char x2_netcnfModuleArgs[112] =
    "icon=host1:/home/xeno/vcd-f/conf/iconjp/SYS_NET.ICO\000iconsys=host1:/home/xeno/vcd-f/conf/iconjp/icon.sys";

char x2_inetctlUsbModuleArgs[56] = "-no_decode\000mc0:/BISLPS-00000DebugSta/net000.cnf";

char x2_inetctlSmapModuleArgs[64] = "-no_decode\000mc0:/BISLPS-00000DebugSta/net001.cnf";

const char x2_lanOpenSearchStatusText[16] = "LanOpen:search";
const char x2_lanName2AddressFailedText[32] = "sceInetName2Address() failed.\n";
const char x2_lanOpenConnectStatusText[16] = "LanOpen:connect";
const char x2_lanInetCreateResultFormat[32] = "sceInetCreate() returns %d\n";
const char x2_lanOpenOpenStatusText[16] = "LanOpen:open";
const char x2_lanInetOpenFailedFormat[32] = "sceInetOpen() failed. ret = %d\n";
const char x2_lanCloseErrorFormat[16] = "close error:%d\n";
const char x2_lanCloseStatusText[16] = "LanClose:close";
const char x2_lanReceiveProgressFormat[24] = "UsbRead:%8x %8d/%8d %8d";
const char x2_usbReadRequestStatusText[16] = "UsbRead:request";
const char x2_usbReadSizeStatusText[24] = "UsbRead:read size";
const char x2_usbWriteRequestStatusText[24] = "UsbWrite:request";
const char x2_usbWriteSizeStatusText[24] = "UsbWrite:read size";
const char x2_usbWriteProgressFormat[24] = "UsbWrite:%8d/%8d";
const char x2_netRegHandlerFailedText[24] = "reg_handler() failed.\n";
const char x2_netWaitGetAddrFailedText[32] = "wait_get_addr() failed.\n";
const char x2_netInvalidAddrText[16] = "invalid addr\n";
const char x2_netLocalAddressFormat[16] = "My address: %s\n";

int x2_netInitState = 0;
int x2_netHostConfigured = 0;
const char x2_netCloseCommand[8] = "CLOSE";
const char x2_netSizeCommand[8] = "SIZE ";
const char x2_netGetCommand[8] = "GET ";
const char x2_netPutCommand[8] = "PUT ";
const char x2_netSendCommand[8] = "SEND ";
const char x2_netRecvCommand[8] = "RECV ";
const char x2_inetModuleName[8] = "inet";
const char x2_netcnfModuleName[8] = "netcnf";
const char x2_inetctlModuleName[8] = "inetctl";
const char x2_usbdModuleName[8] = "usbd";
const char x2_an986ModuleName[8] = "an986";
const char x2_smapModuleName[8] = "smap";
const char x2_msifrpcModuleName[8] = "msifrpc";
const char x2_libnetModuleName[8] = "libnet";
