#include "zohar/zi.h"

#include "zohar/zlog.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <set>
#include <vector>

namespace {

/* Scancodes and gamepad codes of the platform library, by their numbers. */
enum {
    KEY_A = 4,
    KEY_C = 6,
    KEY_D = 7,
    KEY_E = 8,
    KEY_F = 9,
    KEY_I = 12,
    KEY_J = 13,
    KEY_K = 14,
    KEY_L = 15,
    KEY_Q = 20,
    KEY_R = 21,
    KEY_S = 22,
    KEY_V = 25,
    KEY_W = 26,
    KEY_X = 27,
    KEY_Z = 29,
    KEY_1 = 30,
    KEY_3 = 32,
    KEY_RETURN = 40,
    KEY_BACKSPACE = 42,
    KEY_RIGHT = 79,
    KEY_LEFT = 80,
    KEY_DOWN = 81,
    KEY_UP = 82,
};
enum {
    PAD_SOUTH = 0,
    PAD_EAST = 1,
    PAD_WEST = 2,
    PAD_NORTH = 3,
    PAD_BACK = 4,
    PAD_START = 6,
    PAD_LEFT_STICK = 7,
    PAD_RIGHT_STICK = 8,
    PAD_LEFT_SHOULDER = 9,
    PAD_RIGHT_SHOULDER = 10,
    PAD_DPAD_UP = 11,
    PAD_DPAD_DOWN = 12,
    PAD_DPAD_LEFT = 13,
    PAD_DPAD_RIGHT = 14,
};
enum {
    AXIS_LEFT_X = 0,
    AXIS_LEFT_Y = 1,
    AXIS_RIGHT_X = 2,
    AXIS_RIGHT_Y = 3,
    AXIS_LEFT_TRIGGER = 4,
    AXIS_RIGHT_TRIGGER = 5
};

const int kAxisCount = 6;
const int kAxisButtonThreshold = 16384; /* half way, for a button bound to an axis */
const uint32_t kMagic = 0x3143525Au;    /* "ZRC1" */
const uint32_t kVersion = 1;
const size_t kHeaderSize = 4 + 4 + 8 + 4 + 64;

int bit_index(int mask) {
    int index = 0;
    while (mask > 1) {
        mask >>= 1;
        index++;
    }
    return index;
}

struct Port {
    int device = -1; /* gamepad id, -1 for none */
    std::vector<ZiBinding> bindings;
    std::set<uint16_t> pad_buttons;
    int axes[kAxisCount] = {};
    uint8_t motors[2] = {};
    ZiPadState latched = {};
};

struct State {
    std::mutex mutex;
    Port ports[ZI_PORTS];
    std::set<uint16_t> keys, mouse_buttons;
    bool blocked = false;
    uint64_t frames = 0;
    std::vector<uint32_t> anchors;
    std::FILE *record = nullptr;
    std::vector<uint8_t> replay;
    size_t replay_pos = 0;
    bool replaying = false;
};

State g;

ZiPadState rest_state(bool connected) {
    ZiPadState s = {};
    s.sticks[0] = s.sticks[1] = s.sticks[2] = s.sticks[3] = 128;
    s.connected = connected ? 1 : 0;
    s.kind = connected ? ZI_KIND_ANALOG : ZI_KIND_NONE;
    return s;
}

/* How far a source is pushed: 0 to 32767. */
int source_amount(const Port &port, const ZiBinding &b) {
    switch (b.source) {
    case ZI_SOURCE_KEY: return g.keys.count(b.code) ? 32767 : 0;
    case ZI_SOURCE_MOUSE_BUTTON: return g.mouse_buttons.count(b.code) ? 32767 : 0;
    case ZI_SOURCE_PAD_BUTTON: return port.pad_buttons.count(b.code) ? 32767 : 0;
    case ZI_SOURCE_PAD_AXIS_PLUS: return b.code < kAxisCount ? std::max(0, port.axes[b.code]) : 0;
    case ZI_SOURCE_PAD_AXIS_MINUS: return b.code < kAxisCount ? std::min(32767, std::max(0, -port.axes[b.code])) : 0;
    default: return 0;
    }
}

ZiPadState compute(int index) {
    const Port &port = g.ports[index];
    /* Port 1 always has the keyboard. Port 2 exists only with a device or bindings that are held. */
    bool connected = index == 0 || port.device >= 0;
    ZiPadState s = rest_state(connected);
    if (g.blocked)
        return s;
    int amount[ZI_CONTROL_COUNT] = {};
    for (const ZiBinding &b : port.bindings) {
        if (b.control < ZI_CONTROL_COUNT)
            amount[b.control] = std::max(amount[b.control], source_amount(port, b));
    }
    for (int bit = 0; bit < 16; bit++) {
        if (amount[bit] >= kAxisButtonThreshold)
            s.buttons |= static_cast<uint16_t>(1u << bit);
    }
    auto axis = [&](int negative, int positive) {
        int value = 128 + (amount[positive] - amount[negative]) * 127 / 32767;
        return static_cast<uint8_t>(std::clamp(value, 0, 255));
    };
    s.sticks[0] = axis(ZI_CONTROL_RIGHT_STICK_LEFT, ZI_CONTROL_RIGHT_STICK_RIGHT);
    s.sticks[1] = axis(ZI_CONTROL_RIGHT_STICK_UP, ZI_CONTROL_RIGHT_STICK_DOWN);
    s.sticks[2] = axis(ZI_CONTROL_LEFT_STICK_LEFT, ZI_CONTROL_LEFT_STICK_RIGHT);
    s.sticks[3] = axis(ZI_CONTROL_LEFT_STICK_UP, ZI_CONTROL_LEFT_STICK_DOWN);
    if (amount[bit_index(ZI_L2)] > 0 || amount[bit_index(ZI_R2)] > 0 || port.device >= 0)
        s.connected = 1;
    return s;
}

void apply_rumble(const Port &port) {
    if (port.device < 0)
        return;
    /* The small motor is the high-frequency one. The effect is renewed while it lasts. */
    zp_gamepad_rumble(port.device, static_cast<uint16_t>(port.motors[1] * 257),
                      static_cast<uint16_t>(port.motors[0] * 257), port.motors[0] || port.motors[1] ? 1000 : 0);
}

void pack_state(const ZiPadState &s, uint8_t out[16]) {
    out[0] = static_cast<uint8_t>(s.buttons);
    out[1] = static_cast<uint8_t>(s.buttons >> 8);
    std::memcpy(out + 2, s.sticks, 4);
    std::memcpy(out + 6, s.pressure, 8);
    out[14] = s.connected;
    out[15] = s.kind;
}

void unpack_state(const uint8_t in[16], ZiPadState &s) {
    s.buttons = static_cast<uint16_t>(in[0] | (in[1] << 8));
    std::memcpy(s.sticks, in + 2, 4);
    std::memcpy(s.pressure, in + 6, 8);
    s.connected = in[14];
    s.kind = in[15];
}

} // namespace

void zi_bind_defaults(int port) {
    if (port < 0 || port >= ZI_PORTS)
        return;
    std::lock_guard<std::mutex> lock(g.mutex);
    std::vector<ZiBinding> &b = g.ports[port].bindings;
    b.clear();
    auto button = [&](int mask, int source, int code) {
        b.push_back({static_cast<uint8_t>(bit_index(mask)), static_cast<uint8_t>(source), static_cast<uint16_t>(code)});
    };
    auto control = [&](int control_id, int source, int code) {
        b.push_back({static_cast<uint8_t>(control_id), static_cast<uint8_t>(source), static_cast<uint16_t>(code)});
    };
    /* Gamepad: the layout by position. */
    button(ZI_CROSS, ZI_SOURCE_PAD_BUTTON, PAD_SOUTH);
    button(ZI_CIRCLE, ZI_SOURCE_PAD_BUTTON, PAD_EAST);
    button(ZI_SQUARE, ZI_SOURCE_PAD_BUTTON, PAD_WEST);
    button(ZI_TRIANGLE, ZI_SOURCE_PAD_BUTTON, PAD_NORTH);
    button(ZI_SELECT, ZI_SOURCE_PAD_BUTTON, PAD_BACK);
    button(ZI_START, ZI_SOURCE_PAD_BUTTON, PAD_START);
    button(ZI_L3, ZI_SOURCE_PAD_BUTTON, PAD_LEFT_STICK);
    button(ZI_R3, ZI_SOURCE_PAD_BUTTON, PAD_RIGHT_STICK);
    button(ZI_L1, ZI_SOURCE_PAD_BUTTON, PAD_LEFT_SHOULDER);
    button(ZI_R1, ZI_SOURCE_PAD_BUTTON, PAD_RIGHT_SHOULDER);
    button(ZI_L2, ZI_SOURCE_PAD_AXIS_PLUS, AXIS_LEFT_TRIGGER);
    button(ZI_R2, ZI_SOURCE_PAD_AXIS_PLUS, AXIS_RIGHT_TRIGGER);
    button(ZI_UP, ZI_SOURCE_PAD_BUTTON, PAD_DPAD_UP);
    button(ZI_DOWN, ZI_SOURCE_PAD_BUTTON, PAD_DPAD_DOWN);
    button(ZI_LEFT, ZI_SOURCE_PAD_BUTTON, PAD_DPAD_LEFT);
    button(ZI_RIGHT, ZI_SOURCE_PAD_BUTTON, PAD_DPAD_RIGHT);
    control(ZI_CONTROL_LEFT_STICK_LEFT, ZI_SOURCE_PAD_AXIS_MINUS, AXIS_LEFT_X);
    control(ZI_CONTROL_LEFT_STICK_RIGHT, ZI_SOURCE_PAD_AXIS_PLUS, AXIS_LEFT_X);
    control(ZI_CONTROL_LEFT_STICK_UP, ZI_SOURCE_PAD_AXIS_MINUS, AXIS_LEFT_Y);
    control(ZI_CONTROL_LEFT_STICK_DOWN, ZI_SOURCE_PAD_AXIS_PLUS, AXIS_LEFT_Y);
    control(ZI_CONTROL_RIGHT_STICK_LEFT, ZI_SOURCE_PAD_AXIS_MINUS, AXIS_RIGHT_X);
    control(ZI_CONTROL_RIGHT_STICK_RIGHT, ZI_SOURCE_PAD_AXIS_PLUS, AXIS_RIGHT_X);
    control(ZI_CONTROL_RIGHT_STICK_UP, ZI_SOURCE_PAD_AXIS_MINUS, AXIS_RIGHT_Y);
    control(ZI_CONTROL_RIGHT_STICK_DOWN, ZI_SOURCE_PAD_AXIS_PLUS, AXIS_RIGHT_Y);
    if (port != 0)
        return;
    /* Keyboard, on port 1 only: arrows for the direction buttons, four keys for the left stick. */
    button(ZI_UP, ZI_SOURCE_KEY, KEY_UP);
    button(ZI_DOWN, ZI_SOURCE_KEY, KEY_DOWN);
    button(ZI_LEFT, ZI_SOURCE_KEY, KEY_LEFT);
    button(ZI_RIGHT, ZI_SOURCE_KEY, KEY_RIGHT);
    button(ZI_CROSS, ZI_SOURCE_KEY, KEY_Z);
    button(ZI_CIRCLE, ZI_SOURCE_KEY, KEY_X);
    button(ZI_SQUARE, ZI_SOURCE_KEY, KEY_C);
    button(ZI_TRIANGLE, ZI_SOURCE_KEY, KEY_V);
    button(ZI_START, ZI_SOURCE_KEY, KEY_RETURN);
    button(ZI_SELECT, ZI_SOURCE_KEY, KEY_BACKSPACE);
    button(ZI_L1, ZI_SOURCE_KEY, KEY_Q);
    button(ZI_R1, ZI_SOURCE_KEY, KEY_E);
    button(ZI_L2, ZI_SOURCE_KEY, KEY_1);
    button(ZI_R2, ZI_SOURCE_KEY, KEY_3);
    button(ZI_L3, ZI_SOURCE_KEY, KEY_R);
    button(ZI_R3, ZI_SOURCE_KEY, KEY_F);
    control(ZI_CONTROL_LEFT_STICK_LEFT, ZI_SOURCE_KEY, KEY_A);
    control(ZI_CONTROL_LEFT_STICK_RIGHT, ZI_SOURCE_KEY, KEY_D);
    control(ZI_CONTROL_LEFT_STICK_UP, ZI_SOURCE_KEY, KEY_W);
    control(ZI_CONTROL_LEFT_STICK_DOWN, ZI_SOURCE_KEY, KEY_S);
    control(ZI_CONTROL_RIGHT_STICK_LEFT, ZI_SOURCE_KEY, KEY_J);
    control(ZI_CONTROL_RIGHT_STICK_RIGHT, ZI_SOURCE_KEY, KEY_L);
    control(ZI_CONTROL_RIGHT_STICK_UP, ZI_SOURCE_KEY, KEY_I);
    control(ZI_CONTROL_RIGHT_STICK_DOWN, ZI_SOURCE_KEY, KEY_K);
}

void zi_init(void) {
    zi_shutdown();
    for (int i = 0; i < ZI_PORTS; i++) {
        zi_bind_defaults(i);
        g.ports[i].latched = rest_state(i == 0);
    }
}

void zi_shutdown(void) {
    zi_record_stop();
    std::lock_guard<std::mutex> lock(g.mutex);
    for (Port &port : g.ports)
        port = Port();
    g.keys.clear();
    g.mouse_buttons.clear();
    g.blocked = false;
    g.frames = 0;
    g.anchors.clear();
    g.replay.clear();
    g.replay_pos = 0;
    g.replaying = false;
}

void zi_handle_event(const ZpEvent *event) {
    std::lock_guard<std::mutex> lock(g.mutex);
    auto port_of = [&](int device) -> Port * {
        for (Port &port : g.ports) {
            if (port.device == device)
                return &port;
        }
        return nullptr;
    };
    switch (event->type) {
    case ZP_EVENT_KEY_DOWN: g.keys.insert(static_cast<uint16_t>(event->a)); break;
    case ZP_EVENT_KEY_UP: g.keys.erase(static_cast<uint16_t>(event->a)); break;
    case ZP_EVENT_MOUSE_BUTTON:
        if (event->b)
            g.mouse_buttons.insert(static_cast<uint16_t>(event->a));
        else
            g.mouse_buttons.erase(static_cast<uint16_t>(event->a));
        break;
    case ZP_EVENT_FOCUS_LOST:
        /* Keys released while another window has the focus never report it. */
        g.keys.clear();
        g.mouse_buttons.clear();
        break;
    case ZP_EVENT_GAMEPAD_ADDED:
        if (!port_of(event->a)) {
            for (Port &port : g.ports) {
                if (port.device < 0) {
                    port.device = event->a;
                    break;
                }
            }
        }
        break;
    case ZP_EVENT_GAMEPAD_REMOVED:
        if (Port *port = port_of(event->a)) {
            port->device = -1;
            port->pad_buttons.clear();
            std::memset(port->axes, 0, sizeof(port->axes));
        }
        break;
    case ZP_EVENT_GAMEPAD_BUTTON:
        if (Port *port = port_of(event->a)) {
            if (event->c)
                port->pad_buttons.insert(static_cast<uint16_t>(event->b));
            else
                port->pad_buttons.erase(static_cast<uint16_t>(event->b));
        }
        break;
    case ZP_EVENT_GAMEPAD_AXIS:
        if (Port *port = port_of(event->a)) {
            if (event->b >= 0 && event->b < kAxisCount)
                port->axes[event->b] = event->c;
        }
        break;
    default: break;
    }
}

void zi_set_blocked(bool blocked) {
    std::lock_guard<std::mutex> lock(g.mutex);
    g.blocked = blocked;
}

void zi_frame_advance(void) {
    std::lock_guard<std::mutex> lock(g.mutex);
    g.frames++;
    if (g.replaying) {
        /* A record: two pad states, then the anchors of the frame. */
        if (g.replay_pos + 34 <= g.replay.size()) {
            unpack_state(&g.replay[g.replay_pos], g.ports[0].latched);
            unpack_state(&g.replay[g.replay_pos + 16], g.ports[1].latched);
            size_t anchors = static_cast<size_t>(g.replay[g.replay_pos + 32] | (g.replay[g.replay_pos + 33] << 8));
            g.replay_pos += 34 + anchors * 4;
        }
        if (g.replay_pos + 34 > g.replay.size()) {
            g.replaying = false;
            zlog_write(zlog_channel("input"), ZLOG_INFO, "the replay ended after %llu frames",
                       static_cast<unsigned long long>(g.frames));
        }
        g.anchors.clear();
        return;
    }
    for (int i = 0; i < ZI_PORTS; i++)
        g.ports[i].latched = compute(i);
    if (g.record) {
        uint8_t record[34];
        pack_state(g.ports[0].latched, record);
        pack_state(g.ports[1].latched, record + 16);
        record[32] = static_cast<uint8_t>(g.anchors.size());
        record[33] = static_cast<uint8_t>(g.anchors.size() >> 8);
        std::fwrite(record, 1, sizeof(record), g.record);
        for (uint32_t anchor : g.anchors) {
            uint8_t bytes[4] = {static_cast<uint8_t>(anchor), static_cast<uint8_t>(anchor >> 8),
                                static_cast<uint8_t>(anchor >> 16), static_cast<uint8_t>(anchor >> 24)};
            std::fwrite(bytes, 1, 4, g.record);
        }
    }
    g.anchors.clear();
}

void zi_anchor(uint32_t anchor_id) {
    std::lock_guard<std::mutex> lock(g.mutex);
    if (g.anchors.size() < 65535)
        g.anchors.push_back(anchor_id);
}

void zi_pad_poll(int port, ZiPadState *out) {
    std::lock_guard<std::mutex> lock(g.mutex);
    if (port < 0 || port >= ZI_PORTS) {
        *out = rest_state(false);
        return;
    }
    *out = g.ports[port].latched;
}

void zi_pad_rumble(int port, uint8_t small_motor, uint8_t large_motor) {
    std::lock_guard<std::mutex> lock(g.mutex);
    if (port < 0 || port >= ZI_PORTS)
        return;
    Port &p = g.ports[port];
    if (p.motors[0] == small_motor && p.motors[1] == large_motor)
        return;
    p.motors[0] = small_motor;
    p.motors[1] = large_motor;
    apply_rumble(p);
}

int zi_bind_get(int port, ZiBinding *out, int max) {
    std::lock_guard<std::mutex> lock(g.mutex);
    if (port < 0 || port >= ZI_PORTS)
        return 0;
    const std::vector<ZiBinding> &b = g.ports[port].bindings;
    for (int i = 0; i < max && i < static_cast<int>(b.size()); i++)
        out[i] = b[static_cast<size_t>(i)];
    return static_cast<int>(b.size());
}

int zi_bind_set(int port, const ZiBinding *bindings, int count) {
    std::lock_guard<std::mutex> lock(g.mutex);
    if (port < 0 || port >= ZI_PORTS || count < 0)
        return Z_ERROR_INVALID_ARGUMENT;
    for (int i = 0; i < count; i++) {
        if (bindings[i].control >= ZI_CONTROL_COUNT || bindings[i].source < ZI_SOURCE_KEY ||
            bindings[i].source > ZI_SOURCE_PAD_AXIS_MINUS)
            return Z_ERROR_INVALID_ARGUMENT;
    }
    g.ports[port].bindings.assign(bindings, bindings + count);
    return Z_OK;
}

int zi_record_start(const char *path, const char *game_id, uint32_t rate_millihertz, const char *start_state) {
    std::lock_guard<std::mutex> lock(g.mutex);
    if (g.record || g.replaying)
        return Z_ERROR_BUSY;
    std::FILE *f = std::fopen(path, "wb");
    if (!f)
        return Z_ERROR_IO;
    uint8_t header[kHeaderSize] = {};
    auto put_u32 = [&](size_t at, uint32_t v) {
        for (int i = 0; i < 4; i++)
            header[at + static_cast<size_t>(i)] = static_cast<uint8_t>(v >> (8 * i));
    };
    put_u32(0, kMagic);
    put_u32(4, kVersion);
    std::snprintf(reinterpret_cast<char *>(header + 8), 8, "%s", game_id ? game_id : "");
    put_u32(16, rate_millihertz);
    std::snprintf(reinterpret_cast<char *>(header + 20), 64, "%s", start_state ? start_state : "");
    std::fwrite(header, 1, sizeof(header), f);
    g.record = f;
    return Z_OK;
}

int zi_record_stop(void) {
    std::lock_guard<std::mutex> lock(g.mutex);
    if (!g.record)
        return Z_ERROR_NOT_FOUND;
    int result = std::fclose(g.record) == 0 ? Z_OK : Z_ERROR_IO;
    g.record = nullptr;
    return result;
}

int zi_replay_start(const char *path) {
    std::lock_guard<std::mutex> lock(g.mutex);
    if (g.record || g.replaying)
        return Z_ERROR_BUSY;
    std::FILE *f = std::fopen(path, "rb");
    if (!f)
        return Z_ERROR_NOT_FOUND;
    std::vector<uint8_t> data;
    uint8_t buffer[65536];
    size_t n;
    while ((n = std::fread(buffer, 1, sizeof(buffer), f)) > 0)
        data.insert(data.end(), buffer, buffer + n);
    std::fclose(f);
    if (data.size() < kHeaderSize || std::memcmp(data.data(), "ZRC1", 4) != 0)
        return Z_ERROR_FORMAT;
    if (data[4] != kVersion || data[5] || data[6] || data[7])
        return Z_ERROR_UNSUPPORTED;
    g.replay.assign(data.begin() + static_cast<std::ptrdiff_t>(kHeaderSize), data.end());
    g.replay_pos = 0;
    g.replaying = g.replay.size() >= 34;
    return Z_OK;
}

int zi_replay_active(void) {
    std::lock_guard<std::mutex> lock(g.mutex);
    return g.replaying ? 1 : 0;
}

uint64_t zi_frame_count(void) {
    std::lock_guard<std::mutex> lock(g.mutex);
    return g.frames;
}

uint64_t zi_replay_frames_left(void) {
    std::lock_guard<std::mutex> lock(g.mutex);
    if (!g.replaying)
        return 0;
    uint64_t frames = 0;
    size_t pos = g.replay_pos;
    while (pos + 34 <= g.replay.size()) {
        size_t anchors = static_cast<size_t>(g.replay[pos + 32] | (g.replay[pos + 33] << 8));
        pos += 34 + anchors * 4;
        frames++;
    }
    return frames;
}
