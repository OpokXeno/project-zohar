/* The window drawn while Windows holds its thread (zp_set_window_redraw_callback). The test takes the
 * place of the system's loop: it tells the window that a drag begins and then hands out the messages
 * itself, without the program's event functions, as the system does until the user lets go. */
#include "zohar/zp.h"
#include "ztest.h"

#include <windows.h>

struct Seen {
    ZpWindow *window = nullptr;
    int calls = 0, width = 0, height = 0, depth = 0, deepest = 0;
};

static void redraw(void *user) {
    Seen *seen = static_cast<Seen *>(user);
    seen->deepest = ++seen->depth > seen->deepest ? seen->depth : seen->deepest;
    seen->calls++;
    zp_window_get_drawable(seen->window, &seen->width, &seen->height, nullptr);
    seen->depth--;
}

static void hand_out_messages(DWORD milliseconds) {
    const ULONGLONG end = GetTickCount64() + milliseconds;
    while (GetTickCount64() < end) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            DispatchMessageW(&msg);
        Sleep(1);
    }
}

int main() {
    ZTEST_CHECK_EQ(zp_init("zohar-test"), Z_OK);
    ZpWindowDesc desc = {};
    desc.title = "test";
    desc.width = 640;
    desc.height = 480;
    desc.mode = ZP_WINDOWED;
    desc.display = -1;
    desc.hidden = true;
    Seen seen;
    seen.window = zp_window_create(&desc);
    ZpNativeHandle native = {};
    ZTEST_CHECK(seen.window && zp_window_native_handle(seen.window, &native) == Z_OK);
    HWND hwnd = static_cast<HWND>(native.a);
    ZpEvent event;
    while (zp_poll_event(&event)) {
    }
    zp_set_window_redraw_callback(seen.window, redraw, &seen);

    /* Each new size is drawn before the system goes on. */
    SendMessageW(hwnd, WM_ENTERSIZEMOVE, 0, 0);
    for (int i = 1; i <= 20; i++) {
        const int before = seen.calls;
        SetWindowPos(hwnd, nullptr, 0, 0, 640 + i * 10, 480 + i * 5, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        RECT client;
        GetClientRect(hwnd, &client);
        ZTEST_CHECK(seen.calls > before);
        ZTEST_CHECK_EQ(seen.width, client.right);
        ZTEST_CHECK_EQ(seen.height, client.bottom);
    }
    /* Held still, the window goes on being drawn. */
    int before = seen.calls;
    hand_out_messages(400);
    ZTEST_CHECK(seen.calls >= before + 5);
    ZTEST_CHECK_EQ(seen.deepest, 1);
    SendMessageW(hwnd, WM_EXITSIZEMOVE, 0, 0);

    /* Once it is removed it is not called. */
    zp_set_window_redraw_callback(nullptr, nullptr, nullptr);
    before = seen.calls;
    SetWindowPos(hwnd, nullptr, 0, 0, 700, 500, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    ZTEST_CHECK_EQ(seen.calls, before);
    zp_window_destroy(seen.window);
    zp_shutdown();
    ZTEST_END();
}
