//
// Hardened PE WinTab implementation based on XWinTab v0.5.0 (for Qt 6.x WinTab).
//
// Context & thread ownership:
// - DllMain(PROCESS_ATTACH) initializes all critical sections (no loader-lock
//   I/O, no MessageBox, no X11/XCB calls in DllMain).
// - g_lifecycleLock serializes WTOpenW / WTClose and initial GUI probes.
// - g_lock protects g_context, g_deviceInfo and the packet queue. Queue push,
//   PostMessageW and rollback on PostMessageW failure happen atomically under
//   g_lock so queue item order and HWND message order are strictly identical.
//   g_lock is never held while joining the worker thread.
// - The worker thread is the ONLY caller of helper Load / GetSelectedDevice /
//   BeginEvents / CheckEvents / Shutdown while running. Initial probes from
//   WTInfoW/WTOpenW only run when g_thread == NULL and close their helper
//   connection before returning, so helper state is never shared concurrently.
// - HCTX is always non-NULL on WTOpenW success even without a tablet present;
//   the worker polls and hot-attaches automatically when a tablet appears.
//

#define _USE_MATH_DEFINES
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <shlobj.h>
#include <windows.h>

#include "wintab.h"
#include "XWinTabTypes.h"

typedef char assert_logcontext_size[(sizeof(LOGCONTEXTW) == 212) ? 1 : -1];

typedef struct PacketDataTAG {
    UINT pkStatus;
    DWORD pkTime;
    DWORD pkChanged;
    UINT pkSerialNumber;
    DWORD pkButtons;
    LONG pkX;
    LONG pkY;
    UINT pkNormalPressure;
    ORIENTATION pkOrientation;
} PacketData;

typedef char assert_packet_copy_bytes[(sizeof(PacketData) == 44) ? 1 : -1];

#define QK_NORMAL   0u
#define QK_PROX_IN  1u
#define QK_PROX_OUT 2u

typedef struct QueueItemTAG {
    PacketData pkt;
    UINT kind;
    BOOL syncCursor;
} QueueItem;

typedef struct PacketQueueTAG {
    QueueItem *buffer;
    int count;
    int size;
    int nextWrite;
    int nextRead;
} PacketQueue;

typedef struct ContextTAG {
    PacketQueue queue;
    HWND hwnd;
    HCTX handle;
    BOOL enabled;
    BOOL inProximity;
    BOOL cursorSyncPending;
    int requestedQueueSize;
    LONG refExtX;
    LONG refExtY;
    LONG pressureMin;
    LONG pressureSpan;
    LONG lastPkX;
    LONG lastPkY;
    DWORD lastPkTime;
    LOGCONTEXTW logContext;
} Context;

#define INITIAL_QUEUE_CAP 256
#define MAX_QUEUE_CAP (16 * 1024)

static BOOL g_isLoaded;
static BOOL g_helperReady;
static Context g_context;
static DeviceInfo g_deviceInfo;

static CRITICAL_SECTION g_lock;
static CRITICAL_SECTION g_lifecycleLock;
static CRITICAL_SECTION g_logLock;
static CRITICAL_SECTION g_helperLock;
static HMODULE g_module;
static HANDLE g_thread;
static HANDLE g_stopEvent;
static volatile LONG g_threadStop;

static int (WINAPI *pLoad)(void);
static DeviceInfo* (WINAPI *pGetSelectedDevice)(void);
static int (WINAPI *pBeginEvents)(EventCallback callback);
static int (WINAPI *pCheckEvents)(unsigned int timeout);
static int (WINAPI *pShutdown)(void);

#define XWT_PACKET        0
#define XWT_CTXOPEN       1
#define XWT_CTXCLOSE      2
#define XWT_CTXOVERLAP    4
#define XWT_PROXIMITY     5

#define XWINTAB_VERSION_STRINGIFY(S) #S
#define XWINTAB_VERSION_MAJOR 0
#define XWINTAB_VERSION_MINOR 5
#define XWINTAB_NAME(MA,MI) "XWinTab " XWINTAB_VERSION_STRINGIFY(MA) "." \
                                       XWINTAB_VERSION_STRINGIFY(MI)

static const char kXWinTabID[] = XWINTAB_NAME(XWINTAB_VERSION_MAJOR,
                                              XWINTAB_VERSION_MINOR);

static FILE *g_logFile;
static BOOL g_logInitialized;
static BOOL g_logClosed;
static int g_cursorSyncDisabled = -1;

static LONG i32_max(LONG a, LONG b) { return a > b ? a : b; }
static LONG i32_abs(LONG v) { return v < 0 ? -v : v; }


// ----------------
// Logging (lazy, never under loader lock, locked with g_logLock)
//

static void init_log_locked(void) {
    WCHAR wbuffer[MAX_PATH];

    if (g_logInitialized || g_logClosed)
        return;
    g_logInitialized = TRUE;

    DWORD result = GetEnvironmentVariableW(L"XWINTAB_LOG", wbuffer, MAX_PATH);
    if (!result || result >= MAX_PATH)
        return;
    if (wbuffer[0] != L'1' || wbuffer[1] != 0)
        return;

    if (!SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_PROFILE, NULL, 0, wbuffer)))
        return;

    const WCHAR suffix[] = L"\\XWinTabLog.txt";
    const size_t suffix_len = sizeof(suffix) / sizeof(WCHAR);
    size_t path_len = wcslen(wbuffer);

    if (path_len > (MAX_PATH - suffix_len))
        return;

    for (size_t i = 0; i < suffix_len; i++)
        wbuffer[path_len + i] = suffix[i];

    // Append so rapid relaunches do not overwrite crash evidence.
    g_logFile = _wfopen(wbuffer, L"ab");
    if (g_logFile) {
        fprintf(g_logFile, "==== XWinTab hardened build session start ====\n");
        fflush(g_logFile);
    }
}

static void log_str(const char *str) {
    EnterCriticalSection(&g_logLock);
    init_log_locked();
    if (g_logFile && str)
        fprintf(g_logFile, "%s", str);
    LeaveCriticalSection(&g_logLock);
}

static void log_strf(const char *fmt, ...) {
    EnterCriticalSection(&g_logLock);
    init_log_locked();
    if (g_logFile) {
        va_list args;
        va_start(args, fmt);
        vfprintf(g_logFile, fmt, args);
        va_end(args);
    }
    LeaveCriticalSection(&g_logLock);
}

static void close_log(void) {
    EnterCriticalSection(&g_logLock);
    if (g_logFile) {
        fclose(g_logFile);
        g_logFile = NULL;
    }
    g_logClosed = TRUE;
    LeaveCriticalSection(&g_logLock);
}


// ----------------
// Packet Queue (g_lock held by all callers except init/free under lifecycle)
//

static BOOL queue_init(PacketQueue *queue, int initial_size) {
    if (initial_size < 1)
        initial_size = INITIAL_QUEUE_CAP;
    queue->buffer = (QueueItem *)malloc(sizeof(QueueItem) * (size_t)initial_size);
    if (!queue->buffer)
        return FALSE;

    queue->count = 0;
    queue->size = initial_size;
    queue->nextWrite = 0;
    queue->nextRead = 0;
    return TRUE;
}

static QueueItem* queue_peek_head(PacketQueue *queue) {
    if (!queue->buffer || queue->size <= 0 || queue->count <= 0)
        return NULL;
    return &queue->buffer[queue->nextRead];
}

static QueueItem* queue_read(PacketQueue *queue) {
    if (!queue->buffer || queue->size <= 0 || queue->count <= 0)
        return NULL;
    QueueItem *result = &queue->buffer[queue->nextRead];
    queue->count--;
    queue->nextRead = (queue->nextRead + 1) % queue->size;
    return result;
}

static QueueItem* queue_write(PacketQueue *queue) {
    if (!queue->buffer || queue->size <= 0 || queue->count >= queue->size)
        return NULL;
    QueueItem *result = &queue->buffer[queue->nextWrite];
    queue->count++;
    queue->nextWrite = (queue->nextWrite + 1) % queue->size;
    return result;
}

// Caller just pushed an item and still holds g_lock; remove that tail item.
static void queue_rollback_tail(PacketQueue *queue) {
    if (!queue->buffer || queue->count <= 0 || queue->size <= 0)
        return;
    queue->count--;
    queue->nextWrite = (queue->nextWrite - 1 + queue->size) % queue->size;
}

static BOOL queue_resize(PacketQueue *queue, int size) {
    if (size < 1 || size > MAX_QUEUE_CAP)
        return FALSE;
    if (size == queue->size && queue->buffer)
        return TRUE;

    QueueItem *resized = (QueueItem *)malloc(sizeof(QueueItem) * (size_t)size);
    if (!resized)
        return FALSE;

    if (!queue->buffer || queue->size <= 0 || queue->count <= 0) {
        free(queue->buffer);
        queue->buffer = resized;
        queue->size = size;
        queue->nextRead = 0;
        queue->nextWrite = 0;
        queue->count = 0;
        return TRUE;
    }

    int new_count = queue->count > size ? size : queue->count;
    int first_run = queue->size - queue->nextRead;
    if (first_run > new_count)
        first_run = new_count;

    memcpy(resized, &queue->buffer[queue->nextRead],
           sizeof(QueueItem) * (size_t)first_run);
    if (first_run != new_count) {
        int rem = new_count - first_run;
        memcpy(&resized[first_run], queue->buffer,
               sizeof(QueueItem) * (size_t)rem);
    }

    free(queue->buffer);
    queue->buffer = resized;
    queue->size = size;
    queue->count = new_count;
    queue->nextRead = 0;
    queue->nextWrite = (new_count == size) ? 0 : new_count;
    return TRUE;
}

// Remove item at logical index idx (0 = oldest), shifting newer items left.
static void queue_remove_at(PacketQueue *queue, int idx) {
    if (!queue->buffer || queue->size <= 0 || idx < 0 || idx >= queue->count)
        return;
    for (int i = idx; i + 1 < queue->count; i++) {
        int dst = (queue->nextRead + i) % queue->size;
        int src = (queue->nextRead + i + 1) % queue->size;
        queue->buffer[dst] = queue->buffer[src];
    }
    queue->count--;
    queue->nextWrite = (queue->nextWrite - 1 + queue->size) % queue->size;
}

static void queue_free(PacketQueue *queue) {
    free(queue->buffer);
    queue->buffer = NULL;
    queue->size = 0;
    queue->count = 0;
    queue->nextWrite = 0;
    queue->nextRead = 0;
}

// Pushes item, growing capacity dynamically up to MAX_QUEUE_CAP. Never evicts a
// QK_PROX_IN / QK_PROX_OUT item. At hard cap only evicts an older QK_NORMAL.
static QueueItem* queue_push_grow(PacketQueue *queue, const QueueItem *src) {
    QueueItem *dst = queue_write(queue);
    if (!dst && queue->size > 0 && queue->size < MAX_QUEUE_CAP) {
        int new_size = queue->size * 2;
        if (new_size > MAX_QUEUE_CAP)
            new_size = MAX_QUEUE_CAP;
        if (queue_resize(queue, new_size))
            dst = queue_write(queue);
    }
    if (!dst) {
        // Extreme overflow: evict oldest QK_NORMAL only, never a prox item.
        int victim = -1;
        for (int i = 0; i < queue->count; i++) {
            int pos = (queue->nextRead + i) % queue->size;
            if (queue->buffer[pos].kind == QK_NORMAL) {
                victim = i;
                break;
            }
        }
        if (victim < 0) {
            // Queue contains only unprocessed prox items: refuse non-prox push;
            // for prox push drop oldest normal impossible, so return NULL and
            // caller skips posting a matching message (keeps invariant).
            return NULL;
        }
        queue_remove_at(queue, victim);
        dst = queue_write(queue);
    }
    if (dst)
        *dst = *src;
    return dst;
}


// ----------------
// Packet Serialization & Coordinate Mapping
//

typedef struct PacketWriterTAG {
    char *base;
    UINT written;
} PacketWriter;

static void writer_add(PacketWriter *w, const void *src, size_t size) {
    if (w->base)
        memcpy(w->base + w->written, src, size);
    w->written += (UINT)size;
}

// Field order and sizes match qt-pktdef.h PACKET generated from PACKETDATA.
static UINT packet_copy(Context *ctx, const PacketData *packet, void *out) {
    PacketWriter w;
    w.base = (char *)out;
    w.written = 0;
    WTPKT mask = ctx->logContext.lcPktData;

    if (mask & PK_CONTEXT)
        writer_add(&w, &ctx->handle, sizeof(HCTX));
    if (mask & PK_STATUS)
        writer_add(&w, &packet->pkStatus, sizeof(UINT));
    if (mask & PK_TIME)
        writer_add(&w, &packet->pkTime, sizeof(DWORD));
    if (mask & PK_CHANGED)
        writer_add(&w, &packet->pkChanged, sizeof(WTPKT));
    if (mask & PK_SERIAL_NUMBER)
        writer_add(&w, &packet->pkSerialNumber, sizeof(UINT));
    if (mask & PK_CURSOR) {
        UINT data = 1;
        writer_add(&w, &data, sizeof(UINT));
    }
    if (mask & PK_BUTTONS)
        writer_add(&w, &packet->pkButtons, sizeof(DWORD));
    if (mask & PK_X)
        writer_add(&w, &packet->pkX, sizeof(LONG));
    if (mask & PK_Y)
        writer_add(&w, &packet->pkY, sizeof(LONG));
    if (mask & PK_Z) {
        LONG data = 0;
        writer_add(&w, &data, sizeof(LONG));
    }
    if (mask & PK_NORMAL_PRESSURE)
        writer_add(&w, &packet->pkNormalPressure, sizeof(UINT));
    if (mask & PK_TANGENT_PRESSURE) {
        UINT data = 0;
        writer_add(&w, &data, sizeof(UINT));
    }
    if (mask & PK_ORIENTATION)
        writer_add(&w, &packet->pkOrientation, sizeof(ORIENTATION));
    if (mask & PK_ROTATION) {
        ROTATION data;
        data.roPitch = data.roRoll = data.roYaw = 0;
        writer_add(&w, &data, sizeof(ROTATION));
    }
    return w.written;
}

// Maps raw device value in [devMin, devMax] linearly onto [outOrg, outOrg + abs(outExt)].
// Y is mapped Y-down positive (Qt expects pkY in [0, maxY] with maxY = lcInExtY-lcInOrgY).
static LONG map_to_out(LONG value, LONG devMin, LONG devMax,
                       LONG outOrg, LONG outExt) {
    long long span = (long long)devMax - (long long)devMin;
    long long absOut = outExt < 0 ? -(long long)outExt : (long long)outExt;
    long long v = (long long)value - (long long)devMin;
    if (span <= 0)
        return outOrg;
    if (v < 0)
        v = 0;
    if (v > span)
        v = span;
    long long mapped = (v * absOut) / span;
    return (LONG)((long long)outOrg + mapped);
}

static int calculate_azimuth(int x, int y) {
    double angle = atan2(-x, y) + M_PI;
    int result = (int)(0.5 + (angle * 1800.0 / M_PI));
    return result < 3600 ? result : 0;
}


// ----------------
// Event Handling & Proximity Lockstep (g_lock held helpers)
//

static DWORD next_pk_time_locked(void) {
    DWORD now = GetTickCount();
    if (now == 0)
        now = 1;
    g_context.lastPkTime = now;
    return now;
}

static void fill_base_packet_locked(PacketData *pkt, UINT status, DWORD pkButtons,
                                    UINT normalPressure, DWORD serialNum) {
    memset(pkt, 0, sizeof(PacketData));
    pkt->pkStatus = status;
    pkt->pkTime = next_pk_time_locked();
    pkt->pkChanged = g_context.logContext.lcPktData;
    pkt->pkSerialNumber = serialNum;
    pkt->pkButtons = pkButtons;
    pkt->pkX = g_context.lastPkX;
    pkt->pkY = g_context.lastPkY;
    pkt->pkNormalPressure = normalPressure;
}

// Pushes QK_NORMAL item and posts matching WT_PACKET atomically under g_lock.
static BOOL push_normal_locked(const PacketData *pkt) {
    QueueItem item;
    item.kind = QK_NORMAL;
    item.pkt = *pkt;
    item.syncCursor = g_context.cursorSyncPending ? TRUE : FALSE;

    QueueItem *dst = queue_push_grow(&g_context.queue, &item);
    if (!dst)
        return FALSE;

    UINT msgBase = g_context.logContext.lcMsgBase;
    if (!PostMessageW(g_context.hwnd, msgBase + XWT_PACKET,
                      (WPARAM)pkt->pkSerialNumber, (LPARAM)g_context.handle)) {
        queue_rollback_tail(&g_context.queue);
        return FALSE;
    }
    if (item.syncCursor)
        g_context.cursorSyncPending = FALSE;
    return TRUE;
}

// Pushes QK_PROX_IN/OUT item and posts matching WT_PROXIMITY atomically under
// g_lock. On PostMessageW failure rolls back the tail item so queue never has
// an orphan proximity item without its corresponding WT_PROXIMITY message.
static BOOL push_proximity_locked(BOOL is_in, const PacketData *pkt) {
    QueueItem item;
    item.kind = is_in ? QK_PROX_IN : QK_PROX_OUT;
    item.pkt = *pkt;
    item.syncCursor = FALSE;

    QueueItem *dst = queue_push_grow(&g_context.queue, &item);
    if (!dst) {
        // At absolute hard cap full of prox items (practically unreachable),
        // evicting is forbidden; do not post an unbacked message.
        log_str("push_proximity_locked: queue full of prox items, skipped\n");
        return FALSE;
    }

    UINT msgBase = g_context.logContext.lcMsgBase;
    LPARAM lParam = (LPARAM)MAKELPARAM(is_in ? 1 : 0, 1);
    if (!PostMessageW(g_context.hwnd, msgBase + XWT_PROXIMITY,
                      (WPARAM)g_context.handle, lParam)) {
        queue_rollback_tail(&g_context.queue);
        return FALSE;
    }
    return TRUE;
}

// Requires g_lock held and g_context.inProximity == TRUE and enabled.
// Emits pre-leave release normal packet (pkButtons=0, pressure=0 at last valid
// coordinates) BEFORE QK_PROX_OUT so Qt's processTabletEvent delivers
// TabletRelease and clears pointData.state before leaveProximity runs.
static void emit_leave_locked(DWORD serialNum) {
    if (!g_context.inProximity)
        return;

    g_context.cursorSyncPending = FALSE;

    PacketData relPkt;
    fill_base_packet_locked(&relPkt, TPS_PROXIMITY, 0, 0, serialNum);
    push_normal_locked(&relPkt);

    g_context.inProximity = FALSE;

    PacketData outPkt;
    fill_base_packet_locked(&outPkt, 0, 0, 0, serialNum);
    push_proximity_locked(FALSE, &outPkt);
}

// Computes screen pixel matching Qt's scaleCoordinates(pkX, pkY, virtualDesktopArea)
// (vx + pkX*vw/refExtX, vy + pkY*vh/refExtY for Qt's lcOutOrgX/Y=0).
static void packet_to_screen(LONG pkX, LONG pkY, LONG refExtX, LONG refExtY,
                             int *outSx, int *outSy) {
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vw <= 0)
        vw = GetSystemMetrics(SM_CXSCREEN);
    if (vh <= 0)
        vh = GetSystemMetrics(SM_CYSCREEN);
    if (refExtX < 1)
        refExtX = 1;
    if (refExtY < 1)
        refExtY = 1;

    int sx = vx + (int)(((long long)pkX * vw) / refExtX);
    int sy = vy + (int)(((long long)pkY * vh) / refExtY);
    *outSx = sx;
    *outSy = sy;
}

static BOOL cursor_sync_enabled(void) {
    if (g_cursorSyncDisabled < 0) {
        WCHAR envbuf[8];
        DWORD n = GetEnvironmentVariableW(L"XWINTAB_NO_CURSOR_SYNC", envbuf, 8);
        g_cursorSyncDisabled = (n == 1 && envbuf[0] == L'1') ? 1 : 0;
    }
    return g_cursorSyncDisabled == 0;
}

static void WINAPI on_event(EventInfo *ev) {
    static UINT serial = 1;
    if (!ev)
        return;

    EventInfo local = *ev;
    EventType evType = local.type;

    EnterCriticalSection(&g_lock);

    if (!g_context.handle || !g_context.queue.buffer || !g_context.hwnd) {
        LeaveCriticalSection(&g_lock);
        return;
    }

    if (!g_context.enabled) {
        // WTEnable(FALSE) already emitted a clean leave when necessary.
        LeaveCriticalSection(&g_lock);
        return;
    }

    BOOL is_prox_in = (evType == kEventTypeProximityIn);
    BOOL is_prox_out = (evType == kEventTypeProximityOut);

    if (is_prox_out) {
        // Update last known coordinates to current cache before leaving.
        if (g_deviceInfo.id != -1 && (local.x != 0 || local.y != 0)) {
            LONG px = map_to_out(local.x, g_deviceInfo.xAxis.min,
                                 g_deviceInfo.xAxis.max,
                                 g_context.logContext.lcOutOrgX,
                                 g_context.logContext.lcOutExtX);
            LONG py = map_to_out(local.y, g_deviceInfo.yAxis.min,
                                 g_deviceInfo.yAxis.max,
                                 g_context.logContext.lcOutOrgY,
                                 g_context.logContext.lcOutExtY);
            g_context.lastPkX = px;
            g_context.lastPkY = py;
        }
        emit_leave_locked(serial++);
        if (!serial)
            serial = 1;
        LeaveCriticalSection(&g_lock);
        return;
    }

    if (is_prox_in) {
        // Ignore duplicate ProximityIn while already in proximity (keeps Qt
        // m_state stable and preserves strict prox message/packet pairing).
        if (g_context.inProximity) {
            LeaveCriticalSection(&g_lock);
            return;
        }

        LONG px = 0, py = 0;
        if (g_deviceInfo.id != -1) {
            px = map_to_out(local.x, g_deviceInfo.xAxis.min, g_deviceInfo.xAxis.max,
                            g_context.logContext.lcOutOrgX, g_context.logContext.lcOutExtX);
            py = map_to_out(local.y, g_deviceInfo.yAxis.min, g_deviceInfo.yAxis.max,
                            g_context.logContext.lcOutOrgY, g_context.logContext.lcOutExtY);
        }
        g_context.lastPkX = px;
        g_context.lastPkY = py;

        g_context.inProximity = TRUE;
        g_context.cursorSyncPending = TRUE;

        DWORD sn = serial++;
        if (!serial)
            serial = 1;
        PacketData proxPkt;
        DWORD tip = (local.buttonsState & 1u) ? 1u : 0u;
        fill_base_packet_locked(&proxPkt, TPS_PROXIMITY, tip, 0, sn);
        push_proximity_locked(TRUE, &proxPkt);
        LeaveCriticalSection(&g_lock);
        return;
    }

    // Non-proximity event (Motion / ButtonPress / ButtonRelease).
    // Only emit normal packets when enabled AND inProximity; if stylus is
    // already producing in-range events without a prior ProximityIn (or after
    // missed prox), synthesize ProximityIn first, then deliver the normal event
    // AFTER it in both queue and HWND FIFO order.
    if (!g_context.inProximity) {
        if (g_deviceInfo.id == -1) {
            LeaveCriticalSection(&g_lock);
            return;
        }
        LONG px = map_to_out(local.x, g_deviceInfo.xAxis.min, g_deviceInfo.xAxis.max,
                             g_context.logContext.lcOutOrgX, g_context.logContext.lcOutExtX);
        LONG py = map_to_out(local.y, g_deviceInfo.yAxis.min, g_deviceInfo.yAxis.max,
                             g_context.logContext.lcOutOrgY, g_context.logContext.lcOutExtY);
        g_context.lastPkX = px;
        g_context.lastPkY = py;
        g_context.inProximity = TRUE;
        g_context.cursorSyncPending = TRUE;

        DWORD sn = serial++;
        if (!serial)
            serial = 1;
        PacketData proxPkt;
        fill_base_packet_locked(&proxPkt, TPS_PROXIMITY, 0, 0, sn);
        push_proximity_locked(TRUE, &proxPkt);
    }

    LONG px = map_to_out(local.x, g_deviceInfo.xAxis.min, g_deviceInfo.xAxis.max,
                         g_context.logContext.lcOutOrgX, g_context.logContext.lcOutExtX);
    LONG py = map_to_out(local.y, g_deviceInfo.yAxis.min, g_deviceInfo.yAxis.max,
                         g_context.logContext.lcOutOrgY, g_context.logContext.lcOutExtY);
    g_context.lastPkX = px;
    g_context.lastPkY = py;

    // A3: expose ONLY the pen tip button bit (0 or 1) to Qt; side buttons are
    // never mapped into mouse buttons (prevents RightButton color-pick & false
    // TabletRelease when side button is released while tip is still down).
    DWORD pkButtons = (local.buttonsState & 1u) ? 1u : 0u;

    LONG pspan = g_context.pressureSpan > 0 ? g_context.pressureSpan : 1024;
    long long normP = (long long)local.pressure - (long long)g_context.pressureMin;
    if (normP < 0)
        normP = 0;
    if (normP > pspan)
        normP = pspan;
    UINT normalPressure = pkButtons ? (UINT)normP : 0u;

    LONG tiltX = local.xTilt, tiltY = local.yTilt;
    BOOL hasTilt = (g_deviceInfo.id != -1) && (g_deviceInfo.hasTilt != 0);
    LONG maxTilt = i32_max(i32_abs(tiltX), i32_abs(tiltY));
    LONG alt = hasTilt ? (900 - 15 * maxTilt) : 900;
    if (alt < 50)
        alt = 50;
    if (alt > 900)
        alt = 900;

    DWORD sn = serial++;
    if (!serial)
        serial = 1;

    PacketData outPkt;
    memset(&outPkt, 0, sizeof(outPkt));
    outPkt.pkStatus = TPS_PROXIMITY;
    outPkt.pkTime = next_pk_time_locked();
    outPkt.pkChanged = g_context.logContext.lcPktData;
    outPkt.pkSerialNumber = sn;
    outPkt.pkButtons = pkButtons;
    outPkt.pkX = px;
    outPkt.pkY = py;
    outPkt.pkNormalPressure = normalPressure;
    outPkt.pkOrientation.orAltitude = (SHORT)alt;
    outPkt.pkOrientation.orAzimuth = hasTilt ? (SHORT)calculate_azimuth(local.xTilt, local.yTilt) : 0;
    outPkt.pkOrientation.orTwist = 0;

    push_normal_locked(&outPkt);
    LeaveCriticalSection(&g_lock);
}


// ----------------
// Connection and Context Setup
//

static BOOL ensure_helper_loaded(void) {
    EnterCriticalSection(&g_helperLock);
    if (g_helperReady) {
        LeaveCriticalSection(&g_helperLock);
        return TRUE;
    }

    HMODULE mod = LoadLibraryW(L"XWinTabHelper.dll.so");
    if (!mod) {
        log_str("Failed to load XWinTabHelper.dll.so\n");
        LeaveCriticalSection(&g_helperLock);
        return FALSE;
    }

    int (WINAPI *fnLoad)(void) =
        (int (WINAPI *)(void))(void *)GetProcAddress(mod, "Load");
    DeviceInfo* (WINAPI *fnGetDev)(void) =
        (DeviceInfo* (WINAPI *)(void))(void *)GetProcAddress(mod, "GetSelectedDevice");
    int (WINAPI *fnBegin)(EventCallback) =
        (int (WINAPI *)(EventCallback))(void *)GetProcAddress(mod, "BeginEvents");
    int (WINAPI *fnCheck)(unsigned int) =
        (int (WINAPI *)(unsigned int))(void *)GetProcAddress(mod, "CheckEvents");
    int (WINAPI *fnShutdown)(void) =
        (int (WINAPI *)(void))(void *)GetProcAddress(mod, "Shutdown");

    if (!fnLoad || !fnGetDev || !fnBegin || !fnCheck || !fnShutdown) {
        log_str("Failed to resolve helper exports\n");
        FreeLibrary(mod);
        LeaveCriticalSection(&g_helperLock);
        return FALSE;
    }

    pLoad = fnLoad;
    pGetSelectedDevice = fnGetDev;
    pBeginEvents = fnBegin;
    pCheckEvents = fnCheck;
    pShutdown = fnShutdown;
    g_module = mod; // Intentionally kept loaded until process exit.
    g_helperReady = TRUE;
    log_str("Loaded XWinTabHelper.dll.so exports (hardened build)\n");
    LeaveCriticalSection(&g_helperLock);
    return TRUE;
}

// Caller holds g_lifecycleLock and guarantees g_thread == NULL. Performs one
// probe on caller thread and closes its helper connection before returning so
// no xcb_connection_t or helper global is ever shared with the worker thread.
static void probe_device_now(void) {
    DeviceInfo tmp;
    memset(&tmp, 0, sizeof(tmp));
    tmp.id = -1;

    if (ensure_helper_loaded() && pLoad()) {
        DeviceInfo *dev = pGetSelectedDevice();
        if (dev && dev->id != -1)
            tmp = *dev;
    }
    if (pShutdown)
        pShutdown();

    EnterCriticalSection(&g_lock);
    g_deviceInfo = tmp;
    LeaveCriticalSection(&g_lock);
    g_isLoaded = TRUE;

    log_strf("probe_device_now: selected device id %d\n", tmp.id);
}

static void update_pressure_snapshot_locked(const DeviceInfo *dev) {
    if (dev && dev->id != -1 && dev->pressureAxis.max > dev->pressureAxis.min) {
        g_context.pressureMin = dev->pressureAxis.min;
        g_context.pressureSpan = dev->pressureAxis.max - dev->pressureAxis.min;
    } else {
        g_context.pressureMin = 0;
        g_context.pressureSpan = 1024;
    }
}

static DWORD WINAPI thread_func(void *userdata) {
    (void)userdata;
    BOOL eventsActive = FALSE;
    DWORD retryDelayMs = 0;

    log_str("event thread: started\n");

    while (!InterlockedCompareExchange(&g_threadStop, 0, 0)) {
        if (eventsActive) {
            int ok = pCheckEvents(50);
            if (ok)
                continue;

            log_str("event thread: XCB/device error or removal; reconnecting\n");

            // Clean leave (release packet + prox out) before dropping device.
            EventInfo leaveEv;
            memset(&leaveEv, 0, sizeof(leaveEv));
            leaveEv.type = kEventTypeProximityOut;
            on_event(&leaveEv);

            pShutdown(); // Called on worker thread only.

            EnterCriticalSection(&g_lock);
            g_deviceInfo.id = -1;
            LeaveCriticalSection(&g_lock);

            eventsActive = FALSE;
            retryDelayMs = 1000;
            continue;
        }

        DWORD wr = WAIT_TIMEOUT;
        if (g_stopEvent)
            wr = WaitForSingleObject(g_stopEvent, retryDelayMs);
        if (wr == WAIT_OBJECT_0 || InterlockedCompareExchange(&g_threadStop, 0, 0))
            break;

        retryDelayMs = 1000; // Default poll cadence when disconnected/idle.

        if (!ensure_helper_loaded())
            continue;

        if (!pLoad()) {
            pShutdown();
            continue;
        }

        DeviceInfo *dev = pGetSelectedDevice();
        if (!dev || dev->id == -1) {
            pShutdown();
            continue;
        }

        DeviceInfo tmp = *dev;
        if (pBeginEvents(on_event)) {
            EnterCriticalSection(&g_lock);
            g_deviceInfo = tmp;
            // Device attach boundary: inProximity is false here, so updating
            // pressure normalization snapshot cannot tear an active stroke.
            update_pressure_snapshot_locked(&tmp);
            LeaveCriticalSection(&g_lock);
            eventsActive = TRUE;
            log_strf("event thread: BeginEvents ok for device id %d\n", tmp.id);
        } else {
            log_str("event thread: BeginEvents failed; retry in 1s\n");
            pShutdown();
        }
    }

    pShutdown();
    log_str("event thread: exited cleanly\n");
    return 0;
}

static void update_log_context_device_extents(LPLOGCONTEXTW lctx, const DeviceInfo *di) {
    lctx->lcInOrgX = 0;
    lctx->lcInOrgY = 0;
    if (!di || di->id == -1) {
        lctx->lcInExtX = 1024;
        lctx->lcInExtY = 1024;
    } else {
        LONG xspan = di->xAxis.max - di->xAxis.min;
        LONG yspan = di->yAxis.max - di->yAxis.min;
        lctx->lcInExtX = xspan > 0 ? xspan : 1024;
        lctx->lcInExtY = yspan > 0 ? yspan : 1024;
    }
}

static void init_log_context(LPLOGCONTEXTW lctx, const DeviceInfo *di) {
    memset(lctx, 0, sizeof(LOGCONTEXTW));

    for (size_t i = 0; i < sizeof(kXWinTabID); i++)
        lctx->lcName[i] = (WCHAR)(unsigned char)kXWinTabID[i];

    lctx->lcOptions = CXO_SYSTEM;
    lctx->lcStatus = CXS_ONTOP;
    lctx->lcLocks = CXL_INSIZE | CXL_INASPECT | CXL_MARGIN |
                    CXL_SENSITIVITY | CXL_SYSOUT;
    lctx->lcMsgBase = WT_DEFBASE;
    lctx->lcDevice = 0;
    lctx->lcPktRate = 100;
    lctx->lcPktData = PK_CONTEXT | PK_STATUS | PK_SERIAL_NUMBER | PK_TIME |
                      PK_CURSOR | PK_BUTTONS | PK_X | PK_Y |
                      PK_NORMAL_PRESSURE | PK_ORIENTATION;
    lctx->lcPktMode = 0;
    lctx->lcMoveMask = PK_BUTTONS | PK_X | PK_Y | PK_NORMAL_PRESSURE |
                       PK_ORIENTATION;
    lctx->lcBtnDnMask = 0xffffffff;
    lctx->lcBtnUpMask = 0xffffffff;

    update_log_context_device_extents(lctx, di);

    lctx->lcSensX = 65536;
    lctx->lcSensY = 65536;
    lctx->lcSensZ = 65536;
    lctx->lcSysMode = 0;

    lctx->lcSysOrgX = lctx->lcOutOrgX = GetSystemMetrics(SM_XVIRTUALSCREEN);
    lctx->lcSysOrgY = lctx->lcOutOrgY = GetSystemMetrics(SM_YVIRTUALSCREEN);
    lctx->lcSysExtX = lctx->lcOutExtX = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    lctx->lcSysExtY = lctx->lcOutExtY = GetSystemMetrics(SM_CYVIRTUALSCREEN);

    lctx->lcSysSensX = 65536;
    lctx->lcSysSensY = 65536;
}


// ----------------
// API Definitions
//

HCTX WINAPI WTOpenW(HWND hwnd, LPLOGCONTEXTW pLContext, BOOL enable) {
    log_strf("WTOpenW: called (enable=%d)\n", enable ? 1 : 0);

    EnterCriticalSection(&g_lifecycleLock);

    if (!pLContext || !hwnd) {
        LeaveCriticalSection(&g_lifecycleLock);
        return NULL;
    }

    EnterCriticalSection(&g_lock);
    BOOL busy = (g_context.handle != 0 || g_thread != NULL);
    LeaveCriticalSection(&g_lock);
    if (busy) {
        LeaveCriticalSection(&g_lifecycleLock);
        return NULL;
    }

    if (!g_isLoaded)
        probe_device_now();
    ensure_helper_loaded();

    EnterCriticalSection(&g_lock);
    if (g_context.handle != 0 || g_thread != NULL) {
        LeaveCriticalSection(&g_lock);
        LeaveCriticalSection(&g_lifecycleLock);
        return NULL;
    }

    if (!queue_init(&g_context.queue, INITIAL_QUEUE_CAP)) {
        LeaveCriticalSection(&g_lock);
        LeaveCriticalSection(&g_lifecycleLock);
        log_str("WTOpenW: queue_init failed\n");
        return NULL;
    }

    memset(&g_context.logContext, 0, sizeof(g_context.logContext));
    g_context.logContext = *pLContext;
    if (g_context.logContext.lcInExtX <= 0)
        g_context.logContext.lcInExtX = 1024;
    if (g_context.logContext.lcInExtY <= 0)
        g_context.logContext.lcInExtY = 1024;

    g_context.hwnd = hwnd;
    g_context.enabled = enable;
    g_context.inProximity = FALSE;
    g_context.cursorSyncPending = FALSE;
    g_context.requestedQueueSize = 128;
    g_context.refExtX = g_context.logContext.lcInExtX;
    g_context.refExtY = g_context.logContext.lcInExtY;
    update_pressure_snapshot_locked(&g_deviceInfo);
    g_context.logContext.lcStatus = enable ? CXS_ONTOP : CXS_DISABLED;
    g_context.handle = (HCTX)(uintptr_t)128;

    HANDLE stopEv = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!stopEv) {
        g_context.handle = NULL;
        g_context.hwnd = NULL;
        queue_free(&g_context.queue);
        LeaveCriticalSection(&g_lock);
        LeaveCriticalSection(&g_lifecycleLock);
        return NULL;
    }
    g_stopEvent = stopEv;
    InterlockedExchange(&g_threadStop, 0);

    HANDLE th = CreateThread(NULL, 0, thread_func, NULL, 0, NULL);
    if (!th) {
        CloseHandle(g_stopEvent);
        g_stopEvent = NULL;
        g_context.handle = NULL;
        g_context.hwnd = NULL;
        g_context.enabled = FALSE;
        queue_free(&g_context.queue);
        LeaveCriticalSection(&g_lock);
        LeaveCriticalSection(&g_lifecycleLock);
        log_str("WTOpenW: CreateThread failed (rolled back cleanly)\n");
        return NULL;
    }
    g_thread = th;

    HCTX hctx = g_context.handle;
    UINT msgBase = g_context.logContext.lcMsgBase;
    DWORD lcStatus = g_context.logContext.lcStatus;

    // Post open notifications after queue/context state is fully published.
    PostMessageW(hwnd, msgBase + XWT_CTXOPEN, (WPARAM)hctx, (LPARAM)lcStatus);
    PostMessageW(hwnd, msgBase + XWT_CTXOVERLAP, (WPARAM)hctx, (LPARAM)lcStatus);

    LeaveCriticalSection(&g_lock);
    LeaveCriticalSection(&g_lifecycleLock);
    log_strf("WTOpenW: opened handle %p\n", (void *)hctx);
    return hctx;
}

BOOL WINAPI WTClose(HCTX ctx) {
    log_strf("WTClose: called (%p)\n", (void *)ctx);

    EnterCriticalSection(&g_lifecycleLock);

    EnterCriticalSection(&g_lock);
    if (!ctx || g_context.handle != ctx) {
        LeaveCriticalSection(&g_lock);
        LeaveCriticalSection(&g_lifecycleLock);
        return FALSE;
    }

    HCTX oldHandle = g_context.handle;
    HWND oldHwnd = g_context.hwnd;
    UINT msgBase = g_context.logContext.lcMsgBase;
    DWORD lcStatus = g_context.logContext.lcStatus;
    HANDLE threadHandle = g_thread;
    HANDLE stopEvent = g_stopEvent;
    BOOL prevEnabled = g_context.enabled;

    // Disable further event enqueue and signal stop before joining.
    g_context.enabled = FALSE;
    InterlockedExchange(&g_threadStop, 1);
    if (stopEvent)
        SetEvent(stopEvent);
    LeaveCriticalSection(&g_lock);

    // Join worker OUTSIDE g_lock (worker may be finishing a callback or poll).
    if (threadHandle)
        WaitForSingleObject(threadHandle, 5000);
    if (threadHandle) {
        DWORD exitCode = 0;
        if (GetExitCodeThread(threadHandle, &exitCode) && exitCode == STILL_ACTIVE) {
            // Never free memory still referenced by a running thread; leave
            // handles open and fail cleanly rather than corrupting the heap.
            log_str("WTClose: worker did not exit within 5s; aborting close\n");
            EnterCriticalSection(&g_lock);
            g_context.enabled = prevEnabled;
            InterlockedExchange(&g_threadStop, 0);
            LeaveCriticalSection(&g_lock);
            LeaveCriticalSection(&g_lifecycleLock);
            return FALSE;
        }
        CloseHandle(threadHandle);
    }
    if (stopEvent)
        CloseHandle(stopEvent);

    EnterCriticalSection(&g_lock);
    g_thread = NULL;
    g_stopEvent = NULL;
    InterlockedExchange(&g_threadStop, 0);

    // Unconditional cleanup even when context was opened with no tablet.
    queue_free(&g_context.queue);
    memset(&g_context, 0, sizeof(g_context));
    g_isLoaded = FALSE;
    LeaveCriticalSection(&g_lock);

    if (oldHwnd && IsWindow(oldHwnd))
        PostMessageW(oldHwnd, msgBase + XWT_CTXCLOSE, (WPARAM)oldHandle, (LPARAM)lcStatus);

    LeaveCriticalSection(&g_lifecycleLock);
    log_str("WTClose: closed cleanly\n");
    return TRUE;
}

UINT WINAPI WTInfoW(UINT cat, UINT idx, LPVOID ptr) {
    EnterCriticalSection(&g_lifecycleLock);

    if (!g_isLoaded) {
        EnterCriticalSection(&g_lock);
        BOOL haveThread = (g_thread != NULL);
        LeaveCriticalSection(&g_lock);
        if (!haveThread)
            probe_device_now();
        else
            g_isLoaded = TRUE;
    }

    DeviceInfo di;
    EnterCriticalSection(&g_lock);
    di = g_deviceInfo;
    LeaveCriticalSection(&g_lock);
    LeaveCriticalSection(&g_lifecycleLock);

    if ((cat == WTI_DEFCONTEXT || cat == WTI_DEFSYSCTX) && !idx) {
        if (ptr) {
            EnterCriticalSection(&g_lock);
            if (g_context.handle != 0) {
                // Fixed reference extent for the lifetime of this context so
                // Qt maxX/maxY from updateData always match packet mapping.
                LOGCONTEXTW copy = g_context.logContext;
                LeaveCriticalSection(&g_lock);
                init_log_context((LPLOGCONTEXTW)ptr, &di);
                ((LPLOGCONTEXTW)ptr)->lcInOrgX = copy.lcInOrgX;
                ((LPLOGCONTEXTW)ptr)->lcInExtX = copy.lcInExtX;
                ((LPLOGCONTEXTW)ptr)->lcInOrgY = copy.lcInOrgY;
                ((LPLOGCONTEXTW)ptr)->lcInExtY = copy.lcInExtY;
            } else {
                LeaveCriticalSection(&g_lock);
                init_log_context((LPLOGCONTEXTW)ptr, &di);
            }
        }
        return sizeof(LOGCONTEXTW);
    }

    if (cat == WTI_DEVICES && idx == DVC_ORIENTATION) {
        if (ptr) {
            LPAXIS out = (LPAXIS)ptr;
            FIX32 tiltRes = (di.id != -1 && di.hasTilt) ? CASTFIX32(3600) : 0;
            out[0].axMin = 0;
            out[0].axMax = 3600;
            out[0].axUnits = TU_CIRCLE;
            out[0].axResolution = tiltRes;

            out[1].axMin = -900;
            out[1].axMax = 900;
            out[1].axUnits = TU_CIRCLE;
            out[1].axResolution = tiltRes;

            out[2].axMin = 0;
            out[2].axMax = 3600;
            out[2].axUnits = TU_CIRCLE;
            out[2].axResolution = tiltRes;
        }
        return sizeof(AXIS) * 3;
    }

    if (cat == WTI_DEVICES && (idx == DVC_X || idx == DVC_Y)) {
        if (ptr) {
            LPAXIS out = (LPAXIS)ptr;
            LONG span = 1024;
            if (di.id != -1) {
                LONG s = (idx == DVC_X) ? (di.xAxis.max - di.xAxis.min)
                                        : (di.yAxis.max - di.yAxis.min);
                if (s > 0)
                    span = s;
            }
            out->axMin = 0;
            out->axMax = span;
            out->axUnits = TU_INCHES;
            out->axResolution = (di.id != -1 && di.xAxis.resolution) ? (FIX32)di.xAxis.resolution : 1;
        }
        return sizeof(AXIS);
    }

    if (cat == WTI_DEVICES && idx == DVC_NPRESSURE) {
        if (ptr) {
            LPAXIS out = (LPAXIS)ptr;
            LONG pspan = 1024;
            EnterCriticalSection(&g_lock);
            BOOL ctxOpen = (g_context.handle != 0);
            if (ctxOpen)
                pspan = g_context.pressureSpan > 0 ? g_context.pressureSpan : 1024;
            LeaveCriticalSection(&g_lock);
            if (!ctxOpen && di.id != -1 && di.pressureAxis.max > di.pressureAxis.min)
                pspan = di.pressureAxis.max - di.pressureAxis.min;
            // Qt computes minPressure=axMin, maxPressure=axMax and
            // scalePressure(p) = p / (maxPressure - minPressure). We emit
            // pkNormalPressure normalized to [0, pspan], so axMin=0, axMax=pspan.
            out->axMin = 0;
            out->axMax = pspan;
            out->axResolution = (FIX32)((di.pressureAxis.resolution) ? di.pressureAxis.resolution : 1);
            out->axUnits = TU_INCHES;
        }
        return sizeof(AXIS);
    }

    if (cat == WTI_DEVICES && idx == DVC_TPRESSURE) {
        if (ptr) {
            LPAXIS out = (LPAXIS)ptr;
            out->axMin = 0;
            out->axMax = 0;
            out->axResolution = 0;
            out->axUnits = TU_INCHES;
        }
        return sizeof(AXIS);
    }

    if (cat == WTI_DEVICES && idx == DVC_PKTDATA) {
        if (ptr) {
            DWORD *out = (DWORD *)ptr;
            *out = PK_TIME | PK_CURSOR | PK_BUTTONS | PK_X | PK_Y | PK_Z |
                   PK_NORMAL_PRESSURE | PK_TANGENT_PRESSURE | PK_ORIENTATION |
                   PK_STATUS | PK_CHANGED | PK_SERIAL_NUMBER;
        }
        return sizeof(DWORD);
    }

    if (cat == WTI_DEVICES && idx == DVC_PKTMODE) {
        if (ptr)
            *(DWORD *)ptr = 0;
        return sizeof(DWORD);
    }

    if (cat == (WTI_CURSORS + 1) && idx == CSR_PHYSID) {
        if (ptr)
            *(DWORD *)ptr = 0;
        return sizeof(DWORD);
    }

    if (cat == (WTI_CURSORS + 1) && idx == CSR_TYPE) {
        if (ptr)
            *(UINT *)ptr = 0x822;
        return sizeof(UINT);
    }

    if (cat == (WTI_CURSORS + 1) && idx == CSR_SYSBTNMAP) {
        if (ptr) {
            BYTE *out = (BYTE *)ptr;
            memset(out, 0, sizeof(BYTE) * 32);
            // Only map physical button 1 (tip) to logical 1; map side buttons
            // to 0 (Qt NoButton / driver-consumed) so side buttons never
            // become Middle/Right mouse buttons or trigger TabletRelease.
            out[0] = 1;
        }
        return sizeof(BYTE) * 32;
    }

    if (cat == WTI_INTERFACE) {
        if (idx == IFC_WINTABID) {
            if (ptr) {
                WCHAR *out = (WCHAR *)ptr;
                for (size_t i = 0; i < sizeof(kXWinTabID); i++)
                    out[i] = (WCHAR)(unsigned char)kXWinTabID[i];
            }
            return (UINT)(sizeof(kXWinTabID) * sizeof(WCHAR));
        }
        if (idx == IFC_IMPLVERSION) {
            if (ptr)
                *(WORD *)ptr = (WORD)((XWINTAB_VERSION_MAJOR << 8) | XWINTAB_VERSION_MINOR);
            return sizeof(WORD);
        }
        if (idx == IFC_SPECVERSION) {
            if (ptr)
                *(WORD *)ptr = 0x0101;
            return sizeof(WORD);
        }
        if (idx == IFC_NDEVICES || idx == IFC_NCURSORS || idx == IFC_NCONTEXTS) {
            if (ptr)
                *(WORD *)ptr = 1;
            return sizeof(WORD);
        }
        if (idx == IFC_CTXOPTIONS) {
            if (ptr)
                *(DWORD *)ptr = CXO_SYSTEM | CXO_PEN | CXO_MESSAGES | CXO_CSRMESSAGES;
            return sizeof(DWORD);
        }
        if (idx == IFC_NEXTENSIONS) {
            if (ptr)
                *(WORD *)ptr = 0;
            return sizeof(WORD);
        }
    }

    log_strf("WTInfoW: unhandled cat %u idx %u\n", (unsigned)cat, (unsigned)idx);
    return 0;
}

BOOL WINAPI WTEnable(HCTX ctx, BOOL enable) {
    EnterCriticalSection(&g_lock);
    if (!ctx || g_context.handle != ctx || !g_context.hwnd) {
        LeaveCriticalSection(&g_lock);
        return FALSE;
    }

    static UINT enableSerial = 1000000;
    BOOL wasEnabled = g_context.enabled;
    g_context.enabled = enable;
    g_context.logContext.lcStatus = enable ? CXS_ONTOP : CXS_DISABLED;

    if (!enable && wasEnabled && g_context.inProximity) {
        // Disable interrupts proximity cleanly so Qt does not stay PenDown.
        emit_leave_locked(enableSerial++);
    }

    HWND hwnd = g_context.hwnd;
    UINT msgBase = g_context.logContext.lcMsgBase;
    DWORD lcStatus = g_context.logContext.lcStatus;
    WPARAM wparam = (WPARAM)g_context.handle;
    LeaveCriticalSection(&g_lock);

    if (hwnd && IsWindow(hwnd))
        PostMessageW(hwnd, msgBase + XWT_CTXOVERLAP, wparam, (LPARAM)lcStatus);
    return TRUE;
}

BOOL WINAPI WTOverlap(HCTX ctx, BOOL top) {
    (void)top;
    EnterCriticalSection(&g_lock);
    BOOL valid = (ctx && g_context.handle == ctx);
    LeaveCriticalSection(&g_lock);
    return valid ? TRUE : FALSE;
}

int WINAPI WTPacketsGet(HCTX ctx, int count, LPVOID ptr) {
    if (count < 1)
        return 0;

    BOOL syncCursor = FALSE;
    LONG syncPkX = 0, syncPkY = 0, syncRefX = 1, syncRefY = 1;
    int read = 0;

    EnterCriticalSection(&g_lock);
    if (!ctx || g_context.handle != ctx || !g_context.queue.buffer) {
        LeaveCriticalSection(&g_lock);
        return 0;
    }

    char *out = (char *)ptr;
    while (read < count) {
        QueueItem *head = queue_peek_head(&g_context.queue);
        if (!head)
            break;

        if (head->kind != QK_NORMAL) {
            // Proximity item: ONLY a count==1 read (Qt translateTabletProximityEvent)
            // may pop it, and pops ONLY that single item. A count>1 read
            // (translateTabletPacketEvent) must never touch or cross prox items.
            if (count == 1) {
                QueueItem *it = queue_read(&g_context.queue);
                UINT written = packet_copy(&g_context, &it->pkt, out);
                if (out)
                    out += written;
                read = 1;
            }
            break;
        }

        // Head is QK_NORMAL: pop consecutive normal packets up to count, stopping
        // strictly at any proximity head (never crossing a prox item).
        QueueItem *it = queue_read(&g_context.queue);
        if (!syncCursor && it->syncCursor) {
            syncCursor = TRUE;
            syncPkX = it->pkt.pkX;
            syncPkY = it->pkt.pkY;
            syncRefX = g_context.refExtX;
            syncRefY = g_context.refExtY;
        }
        UINT written = packet_copy(&g_context, &it->pkt, out);
        if (out)
            out += written;
        read++;
    }
    LeaveCriticalSection(&g_lock);

    // Sync OS cursor to the exact first normal packet read after ProximityIn so
    // Qt's mouseLocation vs globalPosF manhattan check (< 20px) is satisfied on
    // this very first WT_PACKET -> deterministic PenMode regardless of pen speed.
    if (syncCursor && cursor_sync_enabled()) {
        int sx = 0, sy = 0;
        packet_to_screen(syncPkX, syncPkY, syncRefX, syncRefY, &sx, &sy);
        SetCursorPos(sx, sy);
    }

    return read;
}

int WINAPI WTPacketsPeek(HCTX ctx, int count, LPVOID ptr) {
    if (count < 1)
        return 0;

    EnterCriticalSection(&g_lock);
    if (!ctx || g_context.handle != ctx || !g_context.queue.buffer) {
        LeaveCriticalSection(&g_lock);
        return 0;
    }

    char *out = (char *)ptr;
    int read = 0;
    while (read < count) {
        if (g_context.queue.count <= read)
            break;
        int pos = (g_context.queue.nextRead + read) % g_context.queue.size;
        QueueItem *it = &g_context.queue.buffer[pos];

        if (it->kind != QK_NORMAL) {
            if (count == 1 && read == 0) {
                UINT written = packet_copy(&g_context, &it->pkt, out);
                if (out)
                    out += written;
                read = 1;
            }
            break;
        }

        UINT written = packet_copy(&g_context, &it->pkt, out);
        if (out)
            out += written;
        read++;
    }
    LeaveCriticalSection(&g_lock);
    return read;
}

BOOL WINAPI WTGetW(HCTX ctx, LPLOGCONTEXTW pLContext) {
    if (!pLContext)
        return FALSE;
    EnterCriticalSection(&g_lock);
    if (!ctx || g_context.handle != ctx) {
        LeaveCriticalSection(&g_lock);
        return FALSE;
    }
    *pLContext = g_context.logContext;
    LeaveCriticalSection(&g_lock);
    return TRUE;
}

int WINAPI WTQueueSizeGet(HCTX ctx) {
    EnterCriticalSection(&g_lock);
    int size = (ctx && g_context.handle == ctx) ? g_context.requestedQueueSize : 0;
    LeaveCriticalSection(&g_lock);
    return size;
}

BOOL WINAPI WTQueueSizeSet(HCTX ctx, int size) {
    if (size < 1 || size > MAX_QUEUE_CAP)
        return FALSE;

    EnterCriticalSection(&g_lock);
    if (!ctx || g_context.handle != ctx || !g_context.queue.buffer) {
        LeaveCriticalSection(&g_lock);
        return FALSE;
    }
    // Keep internal ring capacity generous (>= INITIAL_QUEUE_CAP and >= size)
    // while honoring the application's requested queue size value. Overflow
    // grows capacity further dynamically and never evicts prox items.
    g_context.requestedQueueSize = size;
    int wantCap = size > INITIAL_QUEUE_CAP ? size : INITIAL_QUEUE_CAP;
    BOOL ok = TRUE;
    if (g_context.queue.size < wantCap)
        ok = queue_resize(&g_context.queue, wantCap);
    LeaveCriticalSection(&g_lock);
    return ok;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpReserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        InitializeCriticalSection(&g_lock);
        InitializeCriticalSection(&g_lifecycleLock);
        InitializeCriticalSection(&g_logLock);
        InitializeCriticalSection(&g_helperLock);
        memset(&g_deviceInfo, 0, sizeof(g_deviceInfo));
        g_deviceInfo.id = -1;
        DisableThreadLibraryCalls(hModule);
        return TRUE;
    }
    if (reason == DLL_PROCESS_DETACH) {
        // Do not wait on worker threads under loader lock (worker may call
        // LoadLibrary/GetProcAddress in ensure_helper_loaded). On process exit
        // (lpReserved != NULL) OS already terminated threads; never touch locks.
        if (lpReserved == NULL) {
            InterlockedExchange(&g_threadStop, 1);
            if (g_stopEvent)
                SetEvent(g_stopEvent);
            close_log();
        }
        return TRUE;
    }
    return TRUE;
}
