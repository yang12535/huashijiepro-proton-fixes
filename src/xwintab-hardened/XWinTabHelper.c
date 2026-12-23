//
// Hardened native Linux XInput1 helper for XWinTab (based on XWinTab v0.5.0).
//
// Uses libxcb on a dedicated xcb_connection_t that is created, polled and
// disconnected ONLY on the thread currently owning helper state (initial probe
// thread when worker is absent, otherwise exclusively the WinTab worker thread).
// libX11 (and Wine's libX11 / Steam overlay hooks) is never touched here.
//
// Threading contract: caller (WinTab.c) serializes calls to Load /
// GetSelectedDevice / BeginEvents / CheckEvents / Shutdown so at most one thread
// is inside this helper at any time. GetSelectedDevice returns a pointer to a
// static struct that remains valid until the next Load/Shutdown call.
//

#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <windef.h>

// WineGCC defines _WIN32 for us, which makes xcb headers pick Windows types.
// Keep XCB headers on the Unix ABI (and keep WINAPI = ms_abi on x86_64).
#undef _WIN32
#include <xcb/xcb.h>
#include <xcb/xinput.h>
#define _WIN32 1

#include <sys/poll.h>

#include "XWinTabTypes.h"

typedef char assert_key_size[(sizeof(xcb_input_device_key_press_event_t) == 32) ? 1 : -1];
typedef char assert_val_size[(sizeof(xcb_input_device_valuator_event_t) == 32) ? 1 : -1];
typedef char assert_key_devid_off[(offsetof(xcb_input_device_key_press_event_t, device_id) == 31) ? 1 : -1];
typedef char assert_key_detail_off[(offsetof(xcb_input_device_key_press_event_t, detail) == 1) ? 1 : -1];
typedef char assert_val_devid_off[(offsetof(xcb_input_device_valuator_event_t, device_id) == 1) ? 1 : -1];
typedef char assert_val_nval_off[(offsetof(xcb_input_device_valuator_event_t, num_valuators) == 6) ? 1 : -1];
typedef char assert_val_first_off[(offsetof(xcb_input_device_valuator_event_t, first_valuator) == 7) ? 1 : -1];
typedef char assert_val_arr_off[(offsetof(xcb_input_device_valuator_event_t, valuators) == 8) ? 1 : -1];
typedef char assert_vstate_size[(sizeof(xcb_input_valuator_state_t) == 4) ? 1 : -1];
typedef char assert_bstate_size[(sizeof(xcb_input_button_state_t) == 36) ? 1 : -1];
typedef char assert_kstate_size[(sizeof(xcb_input_key_state_t) == 36) ? 1 : -1];
typedef char assert_qstate_reply_size[(sizeof(xcb_input_query_device_state_reply_t) == 32) ? 1 : -1];
typedef char assert_eventinfo_size[(sizeof(EventInfo) == 32) ? 1 : -1];
typedef char assert_deviceinfo_size[(sizeof(DeviceInfo) == 48) ? 1 : -1];

#define MAX_AXES 256
#define PENDING_TIMEOUT_MS 15LL
#define STATE_RECONCILE_INTERVAL_MS 150LL
#define LIVENESS_INTERVAL_MS 2000LL

typedef struct HelperDataTAG {
    DeviceInfo device;
    xcb_connection_t *connection;
    EventCallback callback;
    uint8_t xiEventBase;
    int axisCount;
} HelperData;

static HelperData g_data;

// Last-known raw values indexed by physical XI1 axis number (axis 0=X, 1=Y,
// 2=normal pressure, 3=x-tilt, 4=y-tilt on Wacom stylus devices).
// Updated by DeviceValuator packets (respecting first_valuator) and by
// QueryDeviceState; never zeroed by button/proximity events mid-stroke.
static int32_t g_axisCache[MAX_AXES];

static EventType g_pendingType = kEventTypeUnknown;
static uint32_t g_pendingEventTime;
static int g_pendingActive;
static long long g_pendingSinceMs;
static uint32_t g_buttonsState;
static long long g_lastStateQueryMs;
static long long g_lastLivenessMs;

static const char *g_requiredName;

static long long monotonic_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

static void reset_pending(void) {
    g_pendingType = kEventTypeUnknown;
    g_pendingEventTime = 0;
    g_pendingActive = 0;
    g_pendingSinceMs = 0;
}

static void close_connection(void) {
    if (g_data.connection) {
        xcb_disconnect(g_data.connection);
        g_data.connection = NULL;
    }
    g_data.xiEventBase = 0;
    g_data.callback = NULL;
    g_buttonsState = 0;
    reset_pending();
}

static void init_axis_cache_defaults(void) {
    memset(g_axisCache, 0, sizeof(g_axisCache));
    if (g_data.device.id != -1 && g_data.axisCount >= 3) {
        g_axisCache[0] = (int32_t)(((long long)g_data.device.xAxis.min +
                                   (long long)g_data.device.xAxis.max) / 2);
        g_axisCache[1] = (int32_t)(((long long)g_data.device.yAxis.min +
                                   (long long)g_data.device.yAxis.max) / 2);
        g_axisCache[2] = g_data.device.pressureAxis.min;
    }
}

static void apply_valuators(const xcb_input_device_valuator_event_t *event) {
    unsigned int count = event->num_valuators;
    if (count > 6u)
        count = 6u;

    for (unsigned int j = 0; j < count; j++) {
        unsigned int axis = (unsigned int)event->first_valuator + j;
        if (axis < MAX_AXES && (int)axis < g_data.axisCount)
            g_axisCache[axis] = event->valuators[j];
    }
}

// Wire stride of one XI1 QueryDeviceState InputState record, matching
// libxcb's xcb_input_input_state_sizeof() (verified against disassembly of
// input_state_data_unpack/sizeof in libxcb-xinput.so.0):
//   KEY (0):      36 bytes (class_id, len, num_keys, pad0, keys[32])
//   BUTTON (1):   36 bytes (class_id, len, num_buttons, pad0, buttons[32])
//   VALUATOR (2): 4 + 4*num_valuators bytes (header 4B + int32 values)
// Other class_ids are not valid QueryDeviceState InputState variants (and
// libxcb's input_state_sizeof() returns 0 for them, i.e. a zero-length step).
// Only called with >= 4 readable bytes at p.
static size_t xi1_input_state_stride(const uint8_t *p) {
    switch (p[0]) {
    case XCB_INPUT_INPUT_CLASS_KEY:
        return 36u;
    case XCB_INPUT_INPUT_CLASS_BUTTON:
        return 36u;
    case XCB_INPUT_INPUT_CLASS_VALUATOR:
        return 4u + 4u * (size_t)p[2];
    default:
        return 0u;
    }
}

// Parses an XCB QueryDeviceState reply. Separated out for direct unit testing.
// Defense in depth against malformed/hostile X server or X proxy replies:
// libxcb's input_state_next() never NULLs data when rem reaches 0 and its
// input_state_sizeof() unconditionally unpacks 34B for Key/ButtonState (and
// returns 0 stride for unknown class_id). So we NEVER call input_state_next()
// or classes_iterator() here. Instead we first validate every record with
// pure integer byte offsets against the exact libxcb reply allocation size
// (32 + 4*reply->length), and only then apply state via the same checked
// cursor. Any inconsistency fails closed without partially mutating state.
static void apply_query_state_reply(xcb_input_query_device_state_reply_t *reply) {
    if (!reply || reply->num_classes == 0)
        return;

    size_t total_bytes = 32u + (size_t)reply->length * 4u;
    size_t pos = 32u;

    for (int c = 0; c < (int)reply->num_classes; c++) {
        if (pos > total_bytes || total_bytes - pos < 4u)
            return;
        size_t stride = xi1_input_state_stride((const uint8_t *)reply + pos);
        if (stride == 0 || stride > total_bytes - pos)
            return;
        pos += stride;
    }

    const uint8_t *base = (const uint8_t *)reply;
    pos = 32u;
    for (int c = 0; c < (int)reply->num_classes; c++) {
        const uint8_t *cur = base + pos;
        size_t stride = xi1_input_state_stride(cur);
        uint8_t cid = cur[0];

        if (cid == XCB_INPUT_INPUT_CLASS_BUTTON) {
            const xcb_input_button_state_t *bs =
                (const xcb_input_button_state_t *)cur;
            unsigned int nb = bs->num_buttons;
            if (nb > 32u)
                nb = 32u;
            uint32_t new_buttons = 0;
            // X server stores physical button b (1-based, same numbering as
            // XI1 detail) at SetBit(b->down, b): byte b>>3, bit b&7.
            for (unsigned int b = 1; b <= nb; b++) {
                if (bs->buttons[b >> 3] & (uint8_t)(1u << (b & 7u)))
                    new_buttons |= (uint32_t)1u << (b - 1u);
            }
            g_buttonsState = new_buttons;
        }
        else if (cid == XCB_INPUT_INPUT_CLASS_VALUATOR) {
            const xcb_input_valuator_state_t *vs =
                (const xcb_input_valuator_state_t *)cur;
            int32_t *vals = xcb_input_valuator_state_valuators(vs);
            int nv = xcb_input_valuator_state_valuators_length(vs);
            for (int j = 0; vals && j < nv; j++) {
                if (j >= g_data.axisCount || j >= MAX_AXES)
                    break;
                g_axisCache[j] = vals[j];
            }
        }

        pos += stride;
    }
}

// Synchronous QueryDeviceState on the connection-owning thread.
// Returns 1 on valid reply, 0 on request error / missing reply, -1 if skipped.
static int query_device_state_sync(void) {
    if (!g_data.connection || g_data.device.id < 0 ||
        xcb_connection_has_error(g_data.connection))
        return -1;

    xcb_input_query_device_state_cookie_t cookie =
        xcb_input_query_device_state(g_data.connection, (uint8_t)g_data.device.id);

    xcb_generic_error_t *err = NULL;
    xcb_input_query_device_state_reply_t *reply =
        xcb_input_query_device_state_reply(g_data.connection, cookie, &err);

    int ok = 0;
    if (err || !reply) {
        ok = 0;
    } else {
        apply_query_state_reply(reply);
        g_lastStateQueryMs = monotonic_ms();
        ok = 1;
    }

    free(err);
    free(reply);
    return ok;
}

static void emit_pending(void) {
    EventInfo out;
    if (!g_pendingActive || !g_data.callback)
        return;

    long long pmin = g_data.device.pressureAxis.min;
    long long pspan = (long long)g_data.device.pressureAxis.max - pmin;

    if (g_pendingType != kEventTypeProximityOut && g_data.connection &&
        pspan > 0 && g_data.axisCount >= 3) {
        int pressure_active = ((long long)g_axisCache[2] > pmin + pspan / 100);
        int tip_bit_set = (g_buttonsState & 1u) != 0;
        long long now = monotonic_ms();

        // Rate-limited physical state reconciliation only on disagreement.
        // Normal drawing performs zero extra synchronous round trips.
        if ((pressure_active && !tip_bit_set) ||
            (!pressure_active && tip_bit_set && g_pendingType == kEventTypeMotionNotify)) {
            if (now - g_lastStateQueryMs >= STATE_RECONCILE_INTERVAL_MS)
                query_device_state_sync();
        }
    }

    out.type = g_pendingType;
    out.time = g_pendingEventTime;
    out.x = g_data.axisCount >= 1 ? g_axisCache[0] : 0;
    out.y = g_data.axisCount >= 2 ? g_axisCache[1] : 0;
    out.pressure = g_data.axisCount >= 3 ? g_axisCache[2] : (int)pmin;
    out.xTilt = g_data.axisCount >= 4 ? g_axisCache[3] : 0;
    out.yTilt = g_data.axisCount >= 5 ? g_axisCache[4] : 0;
    out.buttonsState = g_buttonsState;

    if (out.type == kEventTypeProximityOut) {
        out.pressure = (int)pmin;
        out.buttonsState = 0;
        if (g_data.axisCount >= 3)
            g_axisCache[2] = (int32_t)pmin;
    } else if (!(out.buttonsState & 1u)) {
        // Tip not touching: never report non-zero pressure into Qt.
        out.pressure = (int)pmin;
        if (g_data.axisCount >= 3)
            g_axisCache[2] = (int32_t)pmin;
    }

    reset_pending();
    g_data.callback(&out);
}

static void handle_event(const xcb_generic_event_t *xcb_event) {
    const uint8_t kDeviceIDMask = 0x7f;
    const uint8_t kMoreEventsMask = 0x80;

    if (!g_data.xiEventBase || g_data.device.id < 0)
        return;

    int ev_type = (int)xcb_event->response_type - (int)g_data.xiEventBase;
    if (ev_type < 0 || ev_type > XCB_INPUT_PROXIMITY_OUT)
        return;

    EventType type = kEventTypeUnknown;
    switch (ev_type) {
    case XCB_INPUT_DEVICE_BUTTON_PRESS:
        type = kEventTypeButtonPress;
        break;
    case XCB_INPUT_DEVICE_BUTTON_RELEASE:
        type = kEventTypeButtonRelease;
        break;
    case XCB_INPUT_PROXIMITY_IN:
        type = kEventTypeProximityIn;
        break;
    case XCB_INPUT_PROXIMITY_OUT:
        type = kEventTypeProximityOut;
        break;
    case XCB_INPUT_DEVICE_MOTION_NOTIFY:
        type = kEventTypeMotionNotify;
        break;
    case XCB_INPUT_DEVICE_VALUATOR:
        break;
    default:
        return;
    }

    if (ev_type == XCB_INPUT_DEVICE_VALUATOR) {
        const xcb_input_device_valuator_event_t *event =
            (const xcb_input_device_valuator_event_t *)xcb_event;

        if ((event->device_id & kDeviceIDMask) != (uint8_t)g_data.device.id)
            return;

        // Always cache valuators by physical axis index, even for partial
        // follow-up packets (first_valuator > 0) or standalone valuators.
        apply_valuators(event);

        if (g_pendingActive && !(event->device_id & kMoreEventsMask))
            emit_pending();
        return;
    }

    const xcb_input_device_key_press_event_t *event =
        (const xcb_input_device_key_press_event_t *)xcb_event;

    if ((event->device_id & kDeviceIDMask) != (uint8_t)g_data.device.id)
        return;

    // Flush an earlier unfinished multi-event group before starting a new one
    // so no event (especially ButtonRelease) can be stranded or overwritten.
    if (g_pendingActive)
        emit_pending();

    if (type == kEventTypeProximityIn && g_data.connection) {
        query_device_state_sync();
    }

    if (type == kEventTypeButtonPress) {
        if (event->detail >= 1 && event->detail <= 32)
            g_buttonsState |= (uint32_t)1u << (event->detail - 1);
    }
    else if (type == kEventTypeButtonRelease) {
        if (event->detail >= 1 && event->detail <= 32)
            g_buttonsState &= ~((uint32_t)1u << (event->detail - 1));
        if (event->detail == 1 && g_data.axisCount >= 3)
            g_axisCache[2] = (int32_t)g_data.device.pressureAxis.min;
    }
    else if (type == kEventTypeProximityOut) {
        g_buttonsState = 0;
        if (g_data.axisCount >= 3)
            g_axisCache[2] = (int32_t)g_data.device.pressureAxis.min;
    }

    g_pendingType = type;
    g_pendingEventTime = event->time;
    g_pendingActive = 1;
    g_pendingSinceMs = monotonic_ms();

    // Events with MORE_EVENTS have DeviceValuator packet(s) immediately after
    // them on the wire; emit once the last DeviceValuator arrives. Events with
    // no MORE_EVENTS (e.g. button-only press/release) emit immediately while
    // preserving last-known x/y coordinates and valid pressure/buttons.
    if (!(event->device_id & kMoreEventsMask))
        emit_pending();
}

static int check_events(unsigned int timeout) {
    if (!g_data.connection || xcb_connection_has_error(g_data.connection))
        return 0;

    int poll_timeout = (int)timeout;
    if (g_pendingActive) {
        long long rem = PENDING_TIMEOUT_MS - (monotonic_ms() - g_pendingSinceMs);
        if (rem < 0)
            rem = 0;
        if ((long long)poll_timeout > rem)
            poll_timeout = (int)rem;
    }

    xcb_flush(g_data.connection);

    struct pollfd poll_fd;
    poll_fd.fd = xcb_get_file_descriptor(g_data.connection);
    poll_fd.events = POLLIN;
    poll_fd.revents = 0;

    if (poll_fd.fd < 0)
        return 0;

    int ready = poll(&poll_fd, 1, poll_timeout);
    if (ready < 0 && errno != EINTR)
        return 0;

    xcb_generic_event_t *xcb_event = NULL;
    while ((xcb_event = xcb_poll_for_event(g_data.connection)) != NULL) {
        // libxcb mallocs every returned event AND every X11 error (response_type
        // == 0). Free unconditionally on every path (fixes vendor leak of core
        // events/errors which caused unbounded worker-thread heap growth).
        if (g_data.xiEventBase != 0 &&
            xcb_event->response_type >= g_data.xiEventBase) {
            handle_event(xcb_event);
        }
        free(xcb_event);
    }

    if (xcb_connection_has_error(g_data.connection))
        return 0;

    if (g_pendingActive &&
        monotonic_ms() - g_pendingSinceMs >= PENDING_TIMEOUT_MS) {
        emit_pending();
    }

    if (ready > 0 && (poll_fd.revents & (POLLERR | POLLHUP | POLLNVAL)))
        return 0;

    // Periodic device liveness / hot-unplug probe on the worker thread only,
    // never while a multi-event group is pending. Detects USB removal / XI1
    // device id invalidation even when the X server keeps our XCB connection
    // open and simply stops delivering events from the removed device.
    long long now = monotonic_ms();
    if (g_data.device.id >= 0 && !g_pendingActive &&
        now - g_lastLivenessMs >= LIVENESS_INTERVAL_MS) {
        g_lastLivenessMs = now;
        if (query_device_state_sync() == 0)
            return 0;
        if (xcb_connection_has_error(g_data.connection))
            return 0;
    }

    return 1;
}


// ----------------
// Event Subscription
//

static int get_event_classes(xcb_input_event_class_t *classes, int max_classes) {
    int has_button = 0;
    int has_proximity = 0;
    int has_valuator = 0;
    int count = 0;

    if (!g_data.connection)
        return 0;

    const xcb_query_extension_reply_t *ext_info =
        xcb_get_extension_data(g_data.connection, &xcb_input_id);
    if (!ext_info || !ext_info->present || !ext_info->first_event) {
        g_data.xiEventBase = 0;
        return 0;
    }
    int base = g_data.xiEventBase = ext_info->first_event;

    uint8_t device_id = (uint8_t)g_data.device.id;

    // Keep device open on this connection for XI1 event delivery; X server
    // automatically closes it when this connection disconnects.
    xcb_input_open_device_cookie_t cookie =
        xcb_input_open_device(g_data.connection, device_id);

    xcb_generic_error_t *error = NULL;
    xcb_input_open_device_reply_t *reply =
        xcb_input_open_device_reply(g_data.connection, cookie, &error);

    if (!reply || error) {
        free(error);
        free(reply);
        return 0;
    }

    int num_classes = xcb_input_open_device_class_info_length(reply);
    // OpenDevice returns 2-byte InputClassInfo records in a libxcb reply
    // allocation of exactly 32 + 4*reply->length bytes, while libxcb's
    // class_info_length() trusts the raw num_classes byte. Validate count
    // before reading any record; valid X servers always satisfy
    // num_classes <= 2*length (j <= 2*ceil(j/2)).
    if (num_classes < 0 || (size_t)num_classes > 2u * (size_t)reply->length) {
        free(reply);
        return 0;
    }

    xcb_input_input_class_info_t *info =
        xcb_input_open_device_class_info(reply);

    // SelectExtensionEvent XEventClass low byte is the absolute XI1 event type
    // (extension eventBase + offset): verified against xserver Xi/grabdev.c
    // CreateMaskFromList comparing EventInfo[j].type (base+offset) with
    // (*list & 0xff). XCB_INPUT_DEVICE_* constants are base-relative offsets.
    for (int i = 0; i < num_classes && info; i++) {
        xcb_input_event_class_t cls =
            (xcb_input_event_class_t)((g_data.device.id << 8) | base);

        if (info[i].class_id == XCB_INPUT_INPUT_CLASS_BUTTON) {
            if (has_button || count + 2 > max_classes) continue;
            has_button = 1;
            classes[count++] = (xcb_input_event_class_t)(cls + XCB_INPUT_DEVICE_BUTTON_PRESS);
            classes[count++] = (xcb_input_event_class_t)(cls + XCB_INPUT_DEVICE_BUTTON_RELEASE);
        }
        else if (info[i].class_id == XCB_INPUT_INPUT_CLASS_PROXIMITY) {
            if (has_proximity || count + 2 > max_classes) continue;
            has_proximity = 1;
            classes[count++] = (xcb_input_event_class_t)(cls + XCB_INPUT_PROXIMITY_IN);
            classes[count++] = (xcb_input_event_class_t)(cls + XCB_INPUT_PROXIMITY_OUT);
        }
        else if (info[i].class_id == XCB_INPUT_INPUT_CLASS_VALUATOR) {
            if (has_valuator || count + 1 > max_classes) continue;
            has_valuator = 1;
            classes[count++] = (xcb_input_event_class_t)(cls + XCB_INPUT_DEVICE_MOTION_NOTIFY);
        }
    }

    free(reply);
    return count;
}

static int select_events(void) {
    xcb_input_event_class_t event_classes[5];
    int num_classes = get_event_classes(event_classes, 5);
    if (!num_classes || xcb_connection_has_error(g_data.connection))
        return 0;

    const xcb_setup_t *setup = xcb_get_setup(g_data.connection);
    if (!setup || !setup->roots_len)
        return 0;

    xcb_screen_iterator_t screen_itr = xcb_setup_roots_iterator(setup);
    xcb_window_t window = screen_itr.data->root;

    // Select XI1 events on root for THIS dedicated XCB client connection only.
    // Event selection is per-client; it never grabs the device or window and
    // never intercepts events destined to Wine/XWayland/mutter clients.
    xcb_void_cookie_t cookie = xcb_input_select_extension_event_checked(
        g_data.connection, window, (uint16_t)num_classes, event_classes);
    xcb_generic_error_t *err = xcb_request_check(g_data.connection, cookie);
    if (err) {
        free(err);
        return 0;
    }

    xcb_flush(g_data.connection);
    return !xcb_connection_has_error(g_data.connection);
}


// ----------------
// Connection Setup and Device Selection.
//

static int match_token(xcb_str_t *name, const char *match) {
    const char *p, *q, *end;
    p = xcb_str_name(name);
    end = p + xcb_str_name_length(name);

    while (p != end) {
        while (p != end && isspace((unsigned char)*p))
            p++;
        if (p == end)
            break;

        for (q = match; *q && p != end && tolower((unsigned char)*p) == tolower((unsigned char)*q); q++)
            p++;
        if (!*q && (p == end || isspace((unsigned char)*p) || *p == ':'))
            return 1;

        while (p != end && !isspace((unsigned char)*p))
            p++;
    }
    return 0;
}

static int name_contains_ci(xcb_str_t *name, const char *needle) {
    const char *p = xcb_str_name(name);
    int len = xcb_str_name_length(name);
    size_t nlen = strlen(needle);
    if (nlen == 0 || len <= 0 || (size_t)len < nlen)
        return 0;

    for (int i = 0; i <= (int)((size_t)len - nlen); i++) {
        size_t j = 0;
        while (j < nlen &&
               tolower((unsigned char)p[i + (int)j]) ==
               tolower((unsigned char)needle[j]))
            j++;
        if (j == nlen)
            return 1;
    }
    return 0;
}

// Byte length of one XI1 ListInputDevices class record for the only class ids
// Xserver Xi/listdev.c serializes (Key=0 -> 8, Button=1 -> 4, Valuator=2 ->
// 8 + 12 * axes_len). Returns 0 for any other class id so callers fail closed.
static size_t xi1_input_info_stride(const uint8_t *p) {
    switch (p[0]) {
    case XCB_INPUT_INPUT_CLASS_KEY:
        return 8u;
    case XCB_INPUT_INPUT_CLASS_BUTTON:
        return 4u;
    case XCB_INPUT_INPUT_CLASS_VALUATOR:
        return 8u + 12u * (size_t)p[2];
    default:
        return 0u;
    }
}

static int check_device(const xcb_input_device_info_t *device,
                        const xcb_input_input_info_iterator_t *inputItr,
                        xcb_str_t *name, int require_prox) {
    if (!device || !inputItr || !name)
        return 0;

    if (device->device_use != XCB_INPUT_DEVICE_USE_IS_X_EXTENSION_DEVICE &&
        device->device_use != XCB_INPUT_DEVICE_USE_IS_X_EXTENSION_KEYBOARD &&
        device->device_use != XCB_INPUT_DEVICE_USE_IS_X_EXTENSION_POINTER)
        return 0;

    if (device->device_id == 0 || device->device_id > 0x7f)
        return 0;

    if (!g_requiredName || !g_requiredName[0]) {
        // Never select eraser-only or mouse/puck extension devices by accident.
        if (name_contains_ci(name, "eraser") || name_contains_ci(name, "mouse"))
            return 0;
        if (!match_token(name, "stylus") && !match_token(name, "pen"))
            return 0;
    } else {
        const char *name_p = xcb_str_name(name);
        int name_len = xcb_str_name_length(name);
        size_t required_len = strlen(g_requiredName);
        if (name_len < 0 || (size_t)name_len != required_len ||
            strncmp(name_p, g_requiredName, required_len) != 0)
            return 0;
    }

    int class_count = device->num_class_info;
    xcb_input_input_info_iterator_t input_itr = *inputItr;

    int has_prox = 0;
    int has_val = 0;
    xcb_input_button_info_t *button_info = NULL;
    xcb_input_valuator_info_t *valuator_info = NULL;

    while (class_count-- > 0) {
        // xcb_input_input_info_iterator_t.rem counts remaining class RECORDS
        // (decremented by 1 per step), NOT remaining bytes. Comparing it to
        // sizeof(...) wrongly rejects styluses unless enough unrelated class
        // records happen to follow them in ListInputDevices enumeration order.
        if (!input_itr.data || input_itr.rem <= 0)
            return 0;

        uint8_t *raw = (uint8_t *)input_itr.data;
        size_t stride = xi1_input_info_stride(raw);
        if (stride == 0)
            return 0;

        uint8_t cid = raw[0];
        if (cid == XCB_INPUT_INPUT_CLASS_BUTTON) {
            if (!button_info)
                button_info = (xcb_input_button_info_t *)raw;
        }
        else if (cid == XCB_INPUT_INPUT_CLASS_VALUATOR) {
            // First ValuatorInfo chunk holds physical axes 0..N (X/Y/pressure);
            // Xserver splits >20 axes into multiple ValuatorInfo chunks, so keep
            // the first chunk rather than overwriting with a later tail chunk.
            if (!has_val) {
                valuator_info = (xcb_input_valuator_info_t *)raw;
                has_val = 1;
            }
        }

        input_itr.data = (xcb_input_input_info_t *)(raw + stride);
        input_itr.rem -= 1;
        input_itr.index += (int)stride;
    }

    if (!has_val || !valuator_info || valuator_info->axes_len < 3)
        return 0;

    // First pass prefers devices exposing a proximity class (pen/stylus tools).
    if (require_prox && !has_prox)
        return 0;

    xcb_input_axis_info_t *axis = xcb_input_valuator_info_axes(valuator_info);
    if (!axis || xcb_input_valuator_info_axes_length(valuator_info) < 3)
        return 0;

    DeviceInfo tmp;
    memset(&tmp, 0, sizeof(tmp));
    tmp.id = device->device_id;
    tmp.xAxis.min = axis[0].minimum;
    tmp.xAxis.max = axis[0].maximum;
    tmp.xAxis.resolution = axis[0].resolution;
    tmp.yAxis.min = axis[1].minimum;
    tmp.yAxis.max = axis[1].maximum;
    tmp.yAxis.resolution = axis[1].resolution;
    tmp.pressureAxis.min = axis[2].minimum;
    tmp.pressureAxis.max = axis[2].maximum;
    tmp.pressureAxis.resolution = axis[2].resolution;

    int nButtons = button_info ? button_info->num_buttons : 0;
    tmp.nButtons = nButtons > 32 ? 32 : nButtons;
    tmp.hasTilt = valuator_info->axes_len > 4 ? 1 : 0;

    g_data.device = tmp;
    g_data.axisCount = valuator_info->axes_len;
    return 1;
}

static void check_devices(const xcb_input_list_input_devices_reply_t *r, int require_prox) {
    if (!r)
        return;
    int count = xcb_input_list_input_devices_devices_length(r);
    if (count <= 0 || count > 255)
        return;

    xcb_input_device_info_iterator_t dev_itr =
        xcb_input_list_input_devices_devices_iterator(r);
    if (!dev_itr.data)
        return;

    // libxcb allocates reply blocks of exactly 32 + 4 * r->length bytes.
    // Validate all class records and all packed names (uint8 len + bytes, no
    // inter-name padding, per Xi/listdev.c CopyDeviceName) with pure integer
    // byte offsets BEFORE calling check_device on any of them. This never
    // relies on xcb_input_input_info_next or name iterators for pointer math.
    size_t total_bytes = 32u + (size_t)r->length * 4u;
    const uint8_t *base = (const uint8_t *)r;

    size_t devs_off = (size_t)((const uint8_t *)dev_itr.data - base);
    if (devs_off > total_bytes ||
        (size_t)count * sizeof(xcb_input_device_info_t) > total_bytes - devs_off)
        return;

    size_t class_offsets[256];
    size_t pos = devs_off + (size_t)count * sizeof(xcb_input_device_info_t);

    for (int i = 0; i < count; i++) {
        const xcb_input_device_info_t *dev =
            (const xcb_input_device_info_t *)(base + devs_off +
                (size_t)i * sizeof(xcb_input_device_info_t));
        int ncls = (int)dev->num_class_info;
        class_offsets[i] = pos;

        for (int c = 0; c < ncls; c++) {
            if (pos > total_bytes || total_bytes - pos < 2u)
                return;
            size_t stride = xi1_input_info_stride(base + pos);
            if (stride == 0 || stride > total_bytes - pos)
                return;
            pos += stride;
        }
    }

    size_t names_off = pos;
    size_t name_end = names_off;
    for (int i = 0; i < count; i++) {
        if (name_end > total_bytes || total_bytes - name_end < 1u)
            return;
        size_t nlen = (size_t)base[name_end];
        if (nlen > total_bytes - name_end - 1u)
            return;
        name_end += 1u + nlen;
    }

    size_t name_cursor = names_off;
    for (int i = 0; i < count; i++) {
        const xcb_input_device_info_t *dev =
            (const xcb_input_device_info_t *)(base + devs_off +
                (size_t)i * sizeof(xcb_input_device_info_t));
        xcb_str_t *name = (xcb_str_t *)(base + name_cursor);

        xcb_input_input_info_iterator_t dev_classes;
        dev_classes.data = (xcb_input_input_info_t *)(base + class_offsets[i]);
        dev_classes.rem = (int)dev->num_class_info;
        dev_classes.index = (int)class_offsets[i];

        check_device(dev, &dev_classes, name, require_prox);
        if (g_data.device.id != -1)
            return;

        name_cursor += 1u + (size_t)base[name_cursor];
    }
}

static int setup(void) {
    close_connection();
    memset(&g_data.device, 0, sizeof(g_data.device));
    g_data.device.id = -1;
    g_data.axisCount = 0;
    g_buttonsState = 0;
    g_lastStateQueryMs = 0;
    g_lastLivenessMs = 0;
    init_axis_cache_defaults();

    xcb_connection_t *conn = xcb_connect(NULL, NULL);
    if (!conn || xcb_connection_has_error(conn)) {
        if (conn)
            xcb_disconnect(conn);
        return 0;
    }
    g_data.connection = conn;

    const xcb_query_extension_reply_t *ext_info =
        xcb_get_extension_data(conn, &xcb_input_id);
    if (!ext_info || !ext_info->present || !ext_info->first_event) {
        close_connection();
        return 0;
    }
    g_data.xiEventBase = ext_info->first_event;

    xcb_input_list_input_devices_cookie_t dev_list_cookie =
        xcb_input_list_input_devices(conn);

    xcb_generic_error_t *xcb_err = NULL;
    xcb_input_list_input_devices_reply_t *dev_list_reply =
        xcb_input_list_input_devices_reply(conn, dev_list_cookie, &xcb_err);

    if (xcb_err || !dev_list_reply) {
        free(xcb_err);
        free(dev_list_reply);
        close_connection();
        return 0;
    }

    g_requiredName = getenv("XWINTAB_DEVICE");

    // Pass 1: prefer stylus/pen with proximity class; pass 2: any stylus/pen.
    check_devices(dev_list_reply, 1);
    if (g_data.device.id == -1)
        check_devices(dev_list_reply, 0);

    free(dev_list_reply);

    if (xcb_connection_has_error(conn)) {
        close_connection();
        return 0;
    }

    if (g_data.device.id != -1)
        init_axis_cache_defaults();

    return 1;
}


// ----------------
// DLL Exports (called via Wine ELF-builtin spec relay entry points)
//

int WINAPI Load(void) {
    return setup();
}

const DeviceInfo* WINAPI GetSelectedDevice(void) {
    if (g_data.device.id == -1)
        return NULL;
    return &g_data.device;
}

int WINAPI BeginEvents(EventCallback callback) {
    if (!g_data.connection || g_data.device.id == -1 || !callback)
        return 0;
    g_data.callback = callback;
    reset_pending();
    g_buttonsState = 0;
    g_lastStateQueryMs = 0;
    g_lastLivenessMs = monotonic_ms();
    if (!select_events())
        return 0;
    query_device_state_sync();
    return 1;
}

int WINAPI CheckEvents(unsigned int timeout) {
    return check_events(timeout);
}

int WINAPI Shutdown(void) {
    close_connection();
    g_data.device.id = -1;
    return 1;
}
