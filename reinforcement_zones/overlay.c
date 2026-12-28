#define WIN32_LEAN_AND_MEAN
#define UNICODE
#include <windows.h>
#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#ifdef R5K_GAMEPLAY_NATIVE
#include "../enemy_autopause/sdk/include/dk2ml.h"
#include "../enemy_autopause/sdk/include/rake_settings_api.h"
#include "../enemy_autopause/sdk/include/rake_settings_heading.h"
static const DK2ML_API *native_api;
static bool overlay_enabled=true;
/* Independent symbol identities from archived 113/114/116 PDBs. No global
 * relocation delta is used. All bindings are named and RVA-checked. */
typedef struct {
    unsigned version, timestamp, image_size, camera;
    unsigned client, server, gui, imgui, trigger, waypoints, human;
    unsigned render, viewport_list, polyline, line, menu, measure, glyph;
} NativeModernProfile;
static const NativeModernProfile profile_113={
    113,0x6b0b39d0,0x14c6000,0x1920e0,
    0x105d3f0,0x105f398,0x10315c8,0x105f3e0,0x2e0c40,0x2e38e0,0x201df0,
    0x2ff800,0x2fc350,0x316480,0x318080,0x109080,0x31f1a0,0x31f550
};
static const NativeModernProfile profile_114={
    114,0x6b0f18c3,0x14c6000,0x1924d0,
    0x105d400,0x105f3b8,0x10315d8,0x105f400,0x2e13f0,0x2e4090,0x2025c0,
    0x2fffb0,0x2fcb00,0x316c30,0x318830,0x1095b0,0x31f950,0x31fd00
};
/* DK2 114-B (Steam build reported 27084057), exact pair in private audit
 * 46902970659. All addresses independently resolved; 114-A is retained. */
static const NativeModernProfile profile_114_b={
    114,0x6b0fe9fc,0x14a5000,0x187f60,
    0x1039c60,0x103bc18,0x100de38,0x103bc60,0x2c9070,0x2cbd70,0x1f43c0,
    0x2e7530,0x2e3810,0x2ffb60,0x301bd0,0xfad40,0x306070,0x3062e0
};
/* DK2 116 symbol identities independently matched in the
 * matching game PDB. */
static const NativeModernProfile profile_116={
    116,0x6b2bada8,0x1586000,0x1a67e0,
    0x110ede0,0x1110df8,0x10e2fa8,0x1110e08,0x306d50,0x309ce0,0x21a1b0,
    0x327e00,0x323fc0,0x3414f0,0x342fc0,0x10e7e0,0x347fe0,0x3483c0
};
static const NativeModernProfile *modern_profile;
static uintptr_t client_slot,server_slot,gui_slot,imgui_slot;
static uintptr_t trigger_type,waypoints_type,human_template_type;
static uintptr_t spawner_type,object_library_slot;
static unsigned entity_capacity=8000;
static bool show_countdown=true,show_wave_size=true,show_repeat=true,show_trigger_labels=true;
static wchar_t overlay_config[MAX_PATH];
#endif
typedef struct { float position[3], radius; uint32_t first, count; } Entry;
typedef struct { uint32_t id; float x, z; uint32_t referenced;
#ifdef R5K_GAMEPLAY_NATIVE
    unsigned spawner_count;
#endif
} Source;
#ifndef R5K_GAMEPLAY_NATIVE
#include "scanner_paths.h"
#endif

__declspec(dllexport) const char *NAME = "DK2 Reinforcement Entry Overlay";
__declspec(dllexport) const char *DESCRIPTION = "Shows potential reinforcement entries on supported maps.";

typedef bool (*register_fn)(HMODULE, uint32_t);
typedef void (*unregister_fn)(HMODULE);
typedef void (*event_fn)(uint32_t, void *);
typedef void (*log_fn)(HMODULE, int, const char *);
typedef float *(*project_fn)(void *, float *, const float *);

enum { PRESENT_EVENT = 75, MARKER_SIZE = 36, RING_SEGMENTS = 24, MAX_MARKERS = 128,
       MAX_SOURCES = 512, PATH_CAP = 1024 };
#ifndef R5K_GAMEPLAY_NATIVE
typedef struct {
    HWND window;
    bool ring;
    POINT outline[RING_SEGMENTS + 1];
    char label[24];
} Marker;
static Marker markers[MAX_MARKERS];
static ATOM marker_class;
#endif
static HMODULE module;
static uintptr_t image;
static Entry entries[MAX_MARKERS];
static Source sources[MAX_SOURCES];
static unsigned entry_count;
#ifdef R5K_GAMEPLAY_NATIVE
static uintptr_t current_map;
#else
static char current_path[PATH_CAP];
static char scan_path[PATH_CAP];
static wchar_t scan_output[MAX_PATH];
static HANDLE scan_process;
#endif
static bool scan_started;
#ifndef R5K_GAMEPLAY_NATIVE
static unregister_fn unregister_addon;
static event_fn unregister_event;
#endif
static log_fn logger;
#ifndef R5K_GAMEPLAY_NATIVE
static bool checked, compatible;
#endif

static bool read_memory(uintptr_t address, void *out, SIZE_T length) {
    SIZE_T copied = 0;
    return address && ReadProcessMemory(GetCurrentProcess(), (void *)address,
                                        out, length, &copied) && copied == length;
}

#ifndef R5K_GAMEPLAY_NATIVE
static bool supported_build(void) {
    static const unsigned char projection_signature[] = {
        0x48, 0x81, 0xec, 0x88, 0, 0, 0, 0xf3, 0x41, 0x0f, 0x10, 0
    };
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    unsigned char signature[sizeof(projection_signature)];
    image = (uintptr_t)GetModuleHandleW(NULL);
    return read_memory(image, &dos, sizeof(dos)) && dos.e_magic == IMAGE_DOS_SIGNATURE &&
        dos.e_lfanew > 0 && dos.e_lfanew < 4096 &&
        read_memory(image + dos.e_lfanew, &nt, sizeof(nt)) &&
        nt.Signature == IMAGE_NT_SIGNATURE && nt.FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 &&
        read_memory(image + 0x184d70, signature, sizeof(signature)) &&
        !memcmp(signature, projection_signature, sizeof(signature));
}

#endif

#ifdef R5K_GAMEPLAY_NATIVE
static bool active_native_map(uintptr_t *client,uintptr_t *map){
    uint32_t phase;
    return read_memory(client_slot,client,sizeof *client)&&*client&&
        read_memory(*client+0x7e208,&phase,sizeof phase)&&phase==8&&
        read_memory(*client+0x28,map,sizeof *map)&&*map;
}
#else
static bool active_map(uintptr_t *client, char actual[PATH_CAP]) {
    uintptr_t map, path;
    uint32_t phase;
    if (!(read_memory(image+0xff0ea8,client,sizeof *client)&&*client&&
        read_memory(*client+0x7e208,&phase,sizeof phase)&&phase==8&&
        read_memory(*client+0x28,&map,sizeof map)&&map&&
        read_memory(map,&path,sizeof path)))return false;
    if (read_memory(path, actual, PATH_CAP)) return actual[0] && memchr(actual, 0, PATH_CAP);
    for (size_t i = 0; i < PATH_CAP; ++i) {
        if (!read_memory(path + i, &actual[i], 1)) return false;
        if (!actual[i]) return i != 0;
    }
    return false;
}

static bool start_scan(const char *path) {
    wchar_t map[PATH_CAP], directory[MAX_PATH], command[4096];
    if (strchr(path, '"') || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, map, PATH_CAP))
        return false;
    size_t length = wcslen(map);
    if (length < 4 || _wcsicmp(map + length - 4, L".xml")) return false;
    DWORD size = GetTempPathW(MAX_PATH, directory);
    if (!size || size >= MAX_PATH || !GetTempFileNameW(directory, L"dkr", 0, scan_output)) return false;
    int written = swprintf(command, sizeof(command) / sizeof(command[0]),
                           L"\"%ls\" \"%ls\" \"%ls\" \"%ls\" --live-state",
                           python_path, scanner_path, map, scan_output);
    STARTUPINFOW startup = {0};
    PROCESS_INFORMATION process;
    startup.cb = sizeof(startup);
    if (written < 0 || !CreateProcessW(python_path, command, NULL, NULL, FALSE,
                                       CREATE_NO_WINDOW, NULL, NULL, &startup, &process)) {
        if (written >= 0 && logger) {
            char message[100];
            snprintf(message, sizeof(message), "Starting scanner executable failed (Windows error %lu).",
                     (unsigned long)GetLastError());
            logger(module, 1, message);
        }
        DeleteFileW(scan_output);
        return false;
    }
    CloseHandle(process.hThread);
    scan_process = process.hProcess;
    strcpy(scan_path, path);
    return true;
}

static bool read_scan_stream(FILE *file,unsigned *unresolved){
    uint32_t header[3]={0};
    Entry staged_entries[MAX_MARKERS];Source staged_sources[MAX_SOURCES];
    if(fread(header,sizeof header,1,file)!=1||header[0]>MAX_MARKERS||header[2]>MAX_SOURCES||
       fread(staged_entries,sizeof staged_entries[0],header[0],file)!=header[0]||
       fread(staged_sources,sizeof staged_sources[0],header[2],file)!=header[2]||fgetc(file)!=EOF)return false;
    for(uint32_t i=0;i<header[0];i++){
        const Entry *e=&staged_entries[i];
        if(e->first>header[2]||!e->count||e->count>header[2]-e->first||!isfinite(e->radius)||e->radius<0)return false;
        for(unsigned j=0;j<3;j++)if(!isfinite(e->position[j]))return false;
    }
    for(uint32_t i=0;i<header[2];i++)if(!isfinite(staged_sources[i].x)||!isfinite(staged_sources[i].z))return false;
    memcpy(entries,staged_entries,header[0]*sizeof entries[0]);
    memcpy(sources,staged_sources,header[2]*sizeof sources[0]);
    entry_count=header[0];*unresolved=header[1];return true;
}
static bool scan_matches_current(void){
    return !strcmp(current_path,scan_path);
}
static void poll_scan(void) {
    if (!scan_process || WaitForSingleObject(scan_process, 0) == WAIT_TIMEOUT) return;
    DWORD status = 1;
    GetExitCodeProcess(scan_process, &status);
    CloseHandle(scan_process);
    scan_process = NULL;
    if (scan_matches_current()) {
        unsigned unresolved=0;
        bool ok = false;
        FILE *file = status == 0 ? _wfopen(scan_output, L"rb") : NULL;
        if (file) {
            ok = read_scan_stream(file,&unresolved);
            fclose(file);
        }
        if (logger) {
            char message[160];
            if (ok) snprintf(message, sizeof(message), "Active mission scan: %u entries, %u unresolved triggers.",
                             entry_count, unresolved);
            else strcpy(message, "Active mission scan failed. No markers for this mission.");
            logger(module, ok ? 3 : 1, message);
        }
    }
    DeleteFileW(scan_output);
}

#endif

typedef struct {
    uintptr_t trigger;
    int32_t remaining_ms, repeat_ms;
    uint32_t flags;
    bool enabled, referenced;
#ifdef R5K_GAMEPLAY_NATIVE
    unsigned spawner_count;
#endif
} LiveWave;

// The local server stores entities by ID. Match the type and original X/Z
// before interpreting state, since IDs can be reused or remapped.
static bool read_live_wave(uintptr_t server,const Source *source,int32_t now,LiveWave *wave){
    *wave=(LiveWave){.remaining_ms=-1,.repeat_ms=-1};
    uintptr_t object, vtable, get_type;
    uint32_t id;
    float position[3];
    unsigned char data[0xf0];
#ifdef R5K_GAMEPLAY_NATIVE
    unsigned capacity=entity_capacity;
    uintptr_t expected_type=trigger_type;
#else
    unsigned capacity=8000;
    uintptr_t expected_type=image+0x2b91c0;
#endif
    if (!server || source->id >= capacity ||
        !read_memory(server + 0x2e8 + 8 * source->id, &object, sizeof(object)) || !object ||
        !read_memory(object, &vtable, sizeof(vtable)) ||
        !read_memory(vtable + 8, &get_type, sizeof(get_type)) || get_type != expected_type ||
        !read_memory(object + 0x10, &id, sizeof(id)) || id != source->id ||
        !read_memory(object + 0x6c, position, sizeof(position)) ||
        !(fabsf(position[0] - source->x) < 0.05f && fabsf(position[2] - source->z) < 0.05f) ||
        !read_memory(object + 0x118, data, sizeof(data))) return true;
    int32_t repeat, limit, scheduled, fired;
    uint32_t flags;
    memcpy(&flags, data, 4);
    memcpy(&repeat, data + (0x174 - 0x118), 4);
    memcpy(&limit, data + (0x178 - 0x118), 4);
    memcpy(&scheduled, data + (0x1b8 - 0x118), 4);
    memcpy(&fired, data + (0x204 - 0x118), 4);
    bool enabled = data[0x18c - 0x118] != 0;
    bool finished = data[0x200 - 0x118] != 0;
    if (!source->referenced && !(flags & 0x10) && fired > 0 &&
        ((repeat == -1 && finished) || (!enabled && limit >= 0 && fired >= limit)))
        return false;
    *wave=(LiveWave){.trigger=object,.remaining_ms=-1,.repeat_ms=repeat,
        .flags=flags,.enabled=enabled,.referenced=source->referenced!=0};
#ifdef R5K_GAMEPLAY_NATIVE
    wave->spawner_count=source->spawner_count;
#endif
#ifdef R5K_GAMEPLAY_NATIVE
    // Update clears the finished latch when the repeat deadline passes.
    int32_t repeat_due;
    memcpy(&repeat_due, data + (0x1bc - 0x118), 4);
    // Dedicated spawners rearm before their condition and normal delay are
    // evaluated again. A rearm deadline is not a known next spawn deadline.
    if (finished && repeat_due >= now && !source->spawner_count) scheduled=repeat_due;
    if (enabled && scheduled >= now && now >= 0 &&
        (!finished || (!source->spawner_count && repeat_due >= now))) {
#else
    if (enabled && !finished && scheduled >= now && now >= 0) {
#endif
        int64_t remaining = (int64_t)scheduled - now;
        if (remaining <= 86400000)wave->remaining_ms=(int32_t)remaining;
    }
    return true;
}

#ifndef R5K_GAMEPLAY_NATIVE
static bool live_source(uintptr_t server,const Source *source,int32_t now,int32_t *seconds){
    LiveWave wave;
    bool pending=read_live_wave(server,source,now,&wave);
    if(wave.remaining_ms>=0){
        int32_t rounded=(wave.remaining_ms+999)/1000;
        if(*seconds<0||rounded<*seconds)*seconds=rounded;
    }
    return pending;
}
#endif

#ifdef R5K_GAMEPLAY_NATIVE
#include "native_discovery.h"
#endif

#ifdef R5K_GAMEPLAY_NATIVE
static void scan_native_map(uintptr_t map,uintptr_t server){
    if(current_map!=map){
        current_map=map;entry_count=0;scan_started=false;
    }
    if(map&&server&&!scan_started){
        uintptr_t server_map=0;
        if(!read_memory(server+0x28,&server_map,sizeof server_map)||!server_map)return;
        unsigned unresolved=0;
        if(!discover_reinforcements(server,&unresolved))return;
        scan_started=true;
        native_api->Log("Native reinforcement discovery: %u entries, %u unresolved triggers.",entry_count,unresolved);
    }
}
#else
static void scan_map(const char *path) {
    if (strcmp(current_path,path)) {
        strcpy(current_path,path);entry_count=0;scan_started=false;
    }
    poll_scan();
    if (*path && !scan_started && !scan_process) {
        scan_started=true;
        if (!start_scan(path) && logger) logger(module,1,"Could not start active mission scanner.");
    }
}
#endif

#ifndef R5K_GAMEPLAY_NATIVE
static LRESULT CALLBACK marker_proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    if (message == WM_PAINT) {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        RECT area;
        GetClientRect(window, &area);
        FillRect(dc, &area, (HBRUSH)GetStockObject(BLACK_BRUSH));
        HPEN edge = CreatePen(PS_SOLID, 5, RGB(48, 10, 9));
        HPEN red = CreatePen(PS_SOLID, 2, RGB(255, 80, 58));
        if (edge && red) {
            HGDIOBJ previous_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
            HGDIOBJ previous_pen = SelectObject(dc, edge);
            const POINT diamond[] = {{18, 3}, {33, 18}, {18, 33}, {3, 18}, {18, 3}};
            const Marker *state = (const Marker *)GetWindowLongPtrW(window, GWLP_USERDATA);
            const POINT *shape = state && state->ring ? state->outline : diamond;
            int count = state && state->ring ? RING_SEGMENTS + 1 : 5;
            Polyline(dc, shape, count);
            SelectObject(dc, red);
            Polyline(dc, shape, count);
            if (shape == diamond) {
                MoveToEx(dc, 18, 10, NULL);
                LineTo(dc, 18, 20);
                MoveToEx(dc, 18, 24, NULL);
                LineTo(dc, 18, 27);
            }
            if (state && state->label[0]) {
                RECT label = {0, area.bottom - 20, area.right, area.bottom};
                SetTextColor(dc, RGB(255, 240, 225));
                SetBkMode(dc, TRANSPARENT);
                DrawTextA(dc, state->label, -1, &label, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
            }
            SelectObject(dc, previous_pen);
            SelectObject(dc, previous_brush);
        }
        if (edge) DeleteObject(edge);
        if (red) DeleteObject(red);
        EndPaint(window, &paint);
        return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}

static bool create_marker(HWND owner, Marker *state) {
    if (!marker_class) {
        WNDCLASSW cls = {0};
        cls.lpfnWndProc = marker_proc;
        cls.hInstance = module;
        cls.lpszClassName = L"DK2ReinforcementEntryMarker";
        marker_class = RegisterClassW(&cls);
        if (!marker_class) return false;
    }
    HWND marker = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
        MAKEINTATOM(marker_class), L"", WS_POPUP, 0, 0, MARKER_SIZE, MARKER_SIZE,
        owner, NULL, module, NULL);
    if (!marker) return false;
    if (!SetLayeredWindowAttributes(marker, RGB(0, 0, 0), 0, LWA_COLORKEY)) {
        DestroyWindow(marker);
        return false;
    }
    SetWindowLongPtrW(marker, GWLP_USERDATA, (LONG_PTR)state);
    state->window = marker;
    return true;
}

static bool project(uintptr_t client, const float position[3], RECT bounds, POINT *out) {
    float screen[2];
    ((project_fn)(image + 0x184d70))((void *)client, screen, position);
    if (!isfinite(screen[0]) || !isfinite(screen[1]) ||
        fabsf(screen[0]) > 32768 || fabsf(screen[1]) > 32768) return false;
    out->x = lroundf(screen[0]);
    // The game's projection starts at the bottom. Win32 starts at the top.
    out->y = bounds.bottom - lroundf(screen[1]);
    return true;
}

static void show_marker(Marker *state, HWND owner, uintptr_t client, const Entry *entry,
                        RECT bounds, POINT origin, int32_t seconds) {
    POINT center;
    if (!project(client, entry->position, bounds, &center)) goto hide;
    RECT area = {center.x - 18, center.y - 18, center.x + 18, center.y + 18};
    POINT outline[RING_SEGMENTS + 1];
    bool ring = entry->radius > 0;
    if (ring) {
        area = (RECT){center.x, center.y, center.x, center.y};
        for (int i = 0; i < RING_SEGMENTS; ++i) {
            float angle = (6.28318530718f / RING_SEGMENTS) * i;
            float p[3] = {entry->position[0] + cosf(angle) * entry->radius,
                          entry->position[1],
                          entry->position[2] + sinf(angle) * entry->radius};
            if (!project(client, p, bounds, &outline[i])) goto hide;
            if (outline[i].x < area.left) area.left = outline[i].x;
            if (outline[i].x > area.right) area.right = outline[i].x;
            if (outline[i].y < area.top) area.top = outline[i].y;
            if (outline[i].y > area.bottom) area.bottom = outline[i].y;
        }
        InflateRect(&area, 4, 4);
        for (int i = 0; i < RING_SEGMENTS; ++i) {
            outline[i].x -= area.left;
            outline[i].y -= area.top;
        }
        outline[RING_SEGMENTS] = outline[0];
    }
    char label[24] = {0};
    if (seconds >= 0) {
        snprintf(label, sizeof(label), "%ds", seconds);
        if (area.right - area.left < 36) area.right = area.left + 36;
        area.bottom += 20;
    }
    RECT visible;
    if (!IntersectRect(&visible, &area, &bounds) ||
        area.right - area.left > bounds.right || area.bottom - area.top > bounds.bottom) goto hide;
    if (state->window && !IsWindow(state->window)) state->window = NULL;
    if (!state->window && !create_marker(owner, state)) return;
    bool repaint = state->ring != ring || strcmp(state->label, label) ||
                   (ring && memcmp(outline, state->outline, sizeof(outline)));
    state->ring = ring;
    strcpy(state->label, label);
    if (ring) memcpy(state->outline, outline, sizeof(outline));
    OffsetRect(&area, origin.x, origin.y);
    RECT previous;
    if (!IsWindowVisible(state->window) || !GetWindowRect(state->window, &previous) ||
        !EqualRect(&previous, &area)) {
        SetWindowPos(state->window, HWND_TOP, area.left, area.top, area.right - area.left,
                     area.bottom - area.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    if (repaint) InvalidateRect(state->window, NULL, FALSE);
    return;
hide:
    if (state->window && IsWindowVisible(state->window)) ShowWindow(state->window, SW_HIDE);
}

static void on_present(void *runtime) {
    (void)runtime;
    HWND window = GetForegroundWindow();
    DWORD pid = 0;
    DWORD thread = window ? GetWindowThreadProcessId(window, &pid) : 0;
    if (pid != GetCurrentProcessId()) goto hide;
    if (thread != GetCurrentThreadId()) return;
    if (!checked) {
        checked = true;
        compatible = supported_build();
        if (logger) logger(module, compatible ? 3 : 1, compatible
            ? "DK2 reinforcement overlay: projection signature verified."
            : "DK2 reinforcement overlay: required projection signature differs; disabled.");
    }
    uintptr_t client;
    char path[PATH_CAP];
    if (!compatible || !active_map(&client, path)) {
        scan_map("");
        goto hide;
    }
    scan_map(path);
    RECT bounds;
    POINT origin = {0, 0};
    if (!GetClientRect(window, &bounds) || !ClientToScreen(window, &origin)) goto hide;
    uintptr_t server = 0;
    int32_t now = -1;
    if (read_memory(image + 0xff2838, &server, sizeof(server)) && server)
        read_memory(server + 8, &now, sizeof(now));
    for (unsigned i = 0; i < MAX_MARKERS; ++i) {
        bool pending = false;
        int32_t seconds = -1;
        if (i < entry_count) {
            const Entry *entry = &entries[i];
            for (uint32_t j = 0; j < entry->count; ++j)
                pending |= live_source(server, &sources[entry->first + j], now, &seconds);
            if (pending) show_marker(&markers[i], window, client, entry, bounds, origin, seconds);
        }
        if (!pending && markers[i].window && IsWindowVisible(markers[i].window))
            ShowWindow(markers[i].window, SW_HIDE);
    }
    return;
hide:
    for (unsigned i = 0; i < MAX_MARKERS; ++i)
        if (markers[i].window && IsWindowVisible(markers[i].window)) ShowWindow(markers[i].window, SW_HIDE);
}

static void cleanup_overlay(void){
    for(unsigned i=0;i<MAX_MARKERS;i++){
        if(markers[i].window)DestroyWindow(markers[i].window);
        markers[i].window=NULL;
    }
    if(marker_class){UnregisterClassW(MAKEINTATOM(marker_class),module);marker_class=0;}
    if(scan_process){CloseHandle(scan_process);scan_process=NULL;}
    if(scan_output[0])DeleteFileW(scan_output);
}
#else
#include "native_render.h"
static void cleanup_overlay(void){}
#endif
#ifndef R5K_GAMEPLAY_NATIVE
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        module = instance;
        DisableThreadLibraryCalls(instance);
        HMODULE reshade = GetModuleHandleW(L"opengl32.dll");
        if (!reshade) return FALSE;
        register_fn reg = (register_fn)GetProcAddress(reshade, "ReShadeRegisterAddon");
        event_fn reg_event = (event_fn)GetProcAddress(reshade, "ReShadeRegisterEvent");
        unregister_addon = (unregister_fn)GetProcAddress(reshade, "ReShadeUnregisterAddon");
        unregister_event = (event_fn)GetProcAddress(reshade, "ReShadeUnregisterEvent");
        logger = (log_fn)GetProcAddress(reshade, "ReShadeLogMessage");
        if (!reg || !reg_event || !unregister_addon || !unregister_event || !reg(instance, 13))
            return FALSE;
        reg_event(PRESENT_EVENT, (void *)on_present);
    } else if (reason == DLL_PROCESS_DETACH && unregister_event && !reserved) {
        unregister_event(PRESENT_EVENT, (void *)on_present);
        cleanup_overlay();
        unregister_addon(instance);
    }
    return TRUE;
}
#else
static void native_log(HMODULE owner,int level,const char *message){
    (void)owner;(void)level;native_api->Log("%s",message);
}
static const struct {
    const wchar_t *key;
    const char *label;
    bool *value;
    bool default_value;
} overlay_options[]={
    {L"Enabled","Show reinforcement entry markers",&overlay_enabled,true},
    {L"ShowTriggerLabels","Show trigger labels",&show_trigger_labels,true},
    {L"ShowCountdown","Show countdown",&show_countdown,true},
    {L"ShowWaveSize","Show wave size",&show_wave_size,true},
    {L"ShowRepeat","Show repeat behavior",&show_repeat,true}
};

static void overlay_changed(const DK2ML_Option *option,void *user){
    (void)option;(void)user;
    for(unsigned i=0;i<sizeof overlay_options/sizeof overlay_options[0];++i)
        WritePrivateProfileStringW(L"Overlay",overlay_options[i].key,
            *overlay_options[i].value?L"1":L"0",overlay_config);
}
static void draw_overlay_settings(void){
    void (*text)(const char*,...)=(void*)native_api->ResolveSymbol("ImGui::Text");
    bool (*checkbox)(const char*,bool*)=(void*)native_api->ResolveSymbol("ImGui::Checkbox");
    if(!text||!checkbox)return;
    r5k_settings_heading(native_api,text,"Reinforcements Warning",true);
    for(unsigned i=0;i<sizeof overlay_options/sizeof overlay_options[0];++i)
        if(checkbox(overlay_options[i].label,overlay_options[i].value))overlay_changed(NULL,NULL);
}
static void reset_module_settings(void){
    for(unsigned i=0;i<sizeof overlay_options/sizeof overlay_options[0];++i)
        *overlay_options[i].value=overlay_options[i].default_value;
    overlay_changed(NULL,NULL);
}
static const R5K_ResettableSettingsModule overlay_settings={
 {sizeof(R5K_ResettableSettingsModule),"Reinforcements Warning",draw_overlay_settings},reset_module_settings
};
#include "mission_settings_menu.h"

static void overlay_map_loaded(const DK2ML_Event *event,void *user){
    (void)event;(void)user;
    current_map=0;entry_count=0;scan_started=false;
}
// PDB fields used by the modern native path.
static const struct {const char *type,*field;int offset;} modern_fields[]={
        {"GameCommon","m_gameTime",8},{"GameCommon","m_pMap",40},
        {"GameCommon","m_entityPool",744},{"GameClient","m_state",516616},
        {"GameClient","m_camera",1077908},{"GameClient","m_viewport",1078660},
        {"Camera","m_matView",48},{"Camera","m_matProjection",180},
        {"Entity_Common","m_id",16},
        {"Entity_Common","m_targets",80},{"Entity_Common","m_origin",108},
        {"List<unsigned int>","m_list",8},{"List<unsigned int>","m_elements",16},
        {"Trigger_Template::sData","conditions",0},{"Trigger_Template::sData","spawnTemplates",8},
        {"Trigger_Template::sData","spawnCount",56},{"Trigger_Template::sData","repeatDelay",92},
        {"Trigger_Template::sData","repeatCount",96},{"Trigger_Template::sData","enabled",116},
        {"Trigger_Server","m_triggerMoment",440},{"Trigger_Server","m_resetMoment",444},
        {"Trigger_Server","m_isTriggered",512},{"Trigger_Server","m_triggerCounter",516},
        {"Human_Template","type",256},{"Waypoints_Server","m_waypoints",312},
        {"Waypoints","m_vPoints",40},{"Waypoints","m_vParams",64},
        {"Waypoints::sPointParams","radius",8},
        {"List<Vector3>","m_list",8},{"List<Vector3>","m_elements",16},
        {"List<Waypoints::sPointParams>","m_list",8},{"List<Waypoints::sPointParams>","m_elements",16},
        {"ImVector<ImGuiViewportP *>","Size",0},{"ImVector<ImGuiViewportP *>","Data",8},
        {"ImGuiContext","FrameCount",15784},{"ImGuiContext","FrameCountRendered",15792},
        {"ImGuiContext","Viewports",16424},{"ImGuiViewport","Pos",4},{"ImGuiViewport","Size",12},
        {"ImDrawList","_Data",56},{"ImDrawListSharedData","Font",8}
};
static bool audit_modern_layout(const DK2ML_API *loader){
    if(!loader->GetTypeSize||!loader->GetFieldOffset||loader->GetTypeSize("GameCommon")!=516616||
       loader->GetTypeSize("GameServer")!=639176||loader->GetTypeSize("Entity_Server")!=280||
       loader->GetTypeSize("Trigger_Server")!=520||loader->GetTypeSize("Waypoints_Server")!=400||
       loader->GetTypeSize("ImGuiContext")!=25048)return false;
    for(unsigned i=0;i<sizeof modern_fields/sizeof modern_fields[0];++i){
        int found=loader->GetFieldOffset(modern_fields[i].type,modern_fields[i].field);
        if(found!=modern_fields[i].offset){
            loader->Log("Reinforcements layout mismatch: %s::%s = %d, expected %d",
                        modern_fields[i].type,modern_fields[i].field,found,modern_fields[i].offset);
            return false;
        }
    }
    return true;
}

static bool modern_image_matches(const NativeModernProfile *profile){
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    return read_memory(image,&dos,sizeof dos)&&dos.e_magic==IMAGE_DOS_SIGNATURE&&
        dos.e_lfanew>0&&dos.e_lfanew<4096&&
        read_memory(image+(uintptr_t)dos.e_lfanew,&nt,sizeof nt)&&
        nt.Signature==IMAGE_NT_SIGNATURE&&nt.FileHeader.Machine==IMAGE_FILE_MACHINE_AMD64&&
        nt.OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR64_MAGIC&&
        nt.FileHeader.TimeDateStamp==profile->timestamp&&
        nt.OptionalHeader.SizeOfImage==profile->image_size;
}

static bool bind_game(const DK2ML_API *loader){
    unsigned version=loader->GetGameVersion?loader->GetGameVersion():0;
    modern_profile=NULL;
    spawner_type=object_library_slot=0;
    if(version!=112&&version!=113&&version!=114&&version!=116)return false;
    if(!loader->ResolveSymbol||!loader->GetFieldOffset)return false;
    uintptr_t camera=(uintptr_t)loader->ResolveSymbol("GameClient::UpdateCamera");
    if(version==112){
        if(camera<=0x187f70)return false;
        image=camera-0x187f70;
    }else{
        /* Identify the actual mapped game, not its shared integer version.
         * symtest maps the game separately from its own process executable. */
        const NativeModernProfile *profiles[]={&profile_113,&profile_114,&profile_114_b,&profile_116};
        for(unsigned i=0;i<sizeof profiles/sizeof profiles[0];++i){
            const NativeModernProfile *candidate=profiles[i];
            if(candidate->version!=version||camera<=candidate->camera)continue;
            image=camera-candidate->camera;
            if(modern_image_matches(candidate)){
                modern_profile=candidate;
                break;
            }
        }
        if(!modern_profile){
            loader->Log("Reinforcements Warning: game image identity differs from audited build %u.",version);
            image=0;
            return false;
        }
    }
    trigger_type=(uintptr_t)loader->ResolveSymbol("Trigger_Server::GetType");
    waypoints_type=(uintptr_t)loader->ResolveSymbol("Waypoints_Server::GetType");
    human_template_type=(uintptr_t)loader->ResolveSymbol("Human_Template::GetType");
    if(!trigger_type||!waypoints_type||!human_template_type)return false;
    if(modern_profile){
        const NativeModernProfile *profile=modern_profile;
        if(!audit_modern_layout(loader))return false;
        client_slot=(uintptr_t)loader->ResolveSymbol("g_pGameClient");
        server_slot=(uintptr_t)loader->ResolveSymbol("g_pGameServer");
        gui_slot=(uintptr_t)loader->ResolveSymbol("g_pGameGUI");
        imgui_slot=(uintptr_t)loader->ResolveSymbol("GImGui");
        entity_capacity=12000;
        bool matched=client_slot==image+profile->client&&server_slot==image+profile->server&&
               gui_slot==image+profile->gui&&imgui_slot==image+profile->imgui&&
               trigger_type==image+profile->trigger&&waypoints_type==image+profile->waypoints&&
               human_template_type==image+profile->human;
        if(!matched)loader->Log("Reinforcements Warning: audited native slots or type identities differ for PE %08x.",profile->timestamp);
        if(matched&&(profile==&profile_114_b||profile==&profile_116)){
            const bool v116=profile==&profile_116;
            uintptr_t spawner=(uintptr_t)loader->ResolveSymbol("Spawner_Server::GetType");
            uintptr_t library=(uintptr_t)loader->ResolveSymbol("g_pObjectLibrary");
            // Only the optional dedicated Spawner path needs this additional layout.
            // Keep the already validated 114-B path unchanged.
            bool spawner_layout=!v116||
                (loader->GetTypeSize("Spawner_Server")==328&&
                 loader->GetFieldOffset("Spawner_Server","m_spawnEntityTemplate")==312);
            if(spawner_layout&&spawner==image+(v116?0x305fc0:0x2c81c0)&&
               library==image+(v116?0x11105f0:0x103b458)){
                spawner_type=spawner;object_library_slot=library;
            }else{
                loader->Log("Reinforcements Warning: dedicated Spawner bindings or layout differ; retaining standard discovery.");
            }
        }
        return matched;
    }
    client_slot=image+0xff0ea8;server_slot=image+0xff2838;
    gui_slot=image+0xfe71a8;imgui_slot=image+0xff2d48;
    entity_capacity=8000;
    return loader->GetFieldOffset("GameClient","m_state")==0x7e208&&
        trigger_type==image+0x2b91c0&&waypoints_type==image+0x2bb9f0&&
        human_template_type==image+0x1ee8a0;
}

int gameplay_overlay_init(const DK2ML_API *loader,const DK2ML_PluginInfo *info){
    (void)info;native_api=loader;
    if(!loader||loader->apiVersion<3||GetModuleHandleW(L"DK2ReinforcementOverlay.addon64"))return 1;
    if(!bind_game(loader)){
        loader->Log("Reinforcements Warning: unsupported game or layout.");
        return 1;
    }
    void *render=resolve_marker_render(loader);
    if(!render)return 1;
    const wchar_t *dir=loader->GetConfigDir();if(!dir||wcslen(dir)+13>=MAX_PATH)return 1;
    swprintf(overlay_config,MAX_PATH,L"%lssettings.ini",dir);
    for(unsigned i=0;i<sizeof overlay_options/sizeof overlay_options[0];++i)
        *overlay_options[i].value=GetPrivateProfileIntW(L"Overlay",overlay_options[i].key,
            overlay_options[i].default_value,overlay_config)!=0;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        (LPCWSTR)(uintptr_t)&gameplay_overlay_init,&module);
    logger=native_log;
    DK2ML_Option option={0};option.structSize=sizeof option;option.type=DK2ML_OPTION_HEADER;option.label="Reinforcements Warning";
    if(loader->AddOption(&option)!=DK2ML_OK)return 1;
    option.type=DK2ML_OPTION_BOOL;option.onChange=overlay_changed;
    for(unsigned i=0;i<sizeof overlay_options/sizeof overlay_options[0];++i){
        option.label=overlay_options[i].label;
        option.value=overlay_options[i].value;
        if(loader->AddOption(&option)!=DK2ML_OK)return 1;
    }
    if(loader->Subscribe(DK2ML_EVENT_MAP_LOADED,overlay_map_loaded,NULL)!=DK2ML_OK||
       !install_marker_render(loader,render))return 1;
    if(!register_mission_menu(loader,"Reinforcements Warning settings",
        "data/textures/gui/rw_settings_normal.tga","data/textures/gui/rw_settings_hover.tga",
        draw_overlay_settings,reset_module_settings)&&
       loader->PublishInterface("Rake5000.Settings.ReinforcementOverlay",R5K_SETTINGS_API_VERSION,&overlay_settings)!=DK2ML_OK)
        loader->Log("Reinforcements Warning: mission settings unavailable. Use Modloader settings.");
    loader->Log("Native Reinforcement Overlay ready; renders reinforcement entries in the game UI.");return 0;
}
void gameplay_overlay_shutdown(void){cleanup_overlay();}
#endif
