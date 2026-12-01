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
static wchar_t overlay_config[MAX_PATH];
/* Version-specific native identities. Keep the 112 audit; do not activate 113
 * until its server-side and ImGui layouts have been verified against the PDB. */
static uintptr_t native_trigger_type,native_waypoints_type,native_human_template_type;
static unsigned native_pool_limit=8000,native_pool_offset=0x2e8;
#endif
typedef struct { float position[3], radius; uint32_t first, count; } Entry;
typedef struct { uint32_t id; float x, z; uint32_t referenced; } Source;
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
static char current_path[PATH_CAP];
#ifndef R5K_GAMEPLAY_NATIVE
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

static bool active_map(uintptr_t *client, char actual[PATH_CAP]) {
    uintptr_t map, path;
    uint32_t phase;
    if (!(read_memory(image + 0xff0ea8, client, sizeof(*client)) && *client &&
        read_memory(*client + 0x7e208, &phase, sizeof(phase)) && phase == 8 &&
        read_memory(*client + 0x28, &map, sizeof(map)) && map &&
        read_memory(map, &path, sizeof(path)))) return false;
    if (read_memory(path, actual, PATH_CAP)) return actual[0] && memchr(actual, 0, PATH_CAP);
    for (size_t i = 0; i < PATH_CAP; ++i) {
        if (!read_memory(path + i, &actual[i], 1)) return false;
        if (!actual[i]) return i != 0;
    }
    return false;
}

#ifndef R5K_GAMEPLAY_NATIVE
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

// The local server stores entities by ID. Match the type and original X/Z
// before interpreting state, since IDs can be reused or remapped.
static bool live_source(uintptr_t server, const Source *source, int32_t now,
                        int32_t *seconds) {
    uintptr_t object, vtable, get_type;
    uint32_t id;
    float position[3];
    unsigned char data[0xf0];
#ifdef R5K_GAMEPLAY_NATIVE
    const unsigned pool_limit=native_pool_limit,pool_offset=native_pool_offset;
    const uintptr_t trigger_type=native_trigger_type;
#else
    const unsigned pool_limit=8000,pool_offset=0x2e8;
    const uintptr_t trigger_type=image+0x2b91c0;
#endif
    if (!server || source->id >= pool_limit ||
        !read_memory(server + pool_offset + 8 * source->id, &object, sizeof(object)) || !object ||
        !read_memory(object, &vtable, sizeof(vtable)) ||
        !read_memory(vtable + 8, &get_type, sizeof(get_type)) || get_type != trigger_type ||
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
#ifdef R5K_GAMEPLAY_NATIVE
    // Update clears the finished latch when the repeat deadline passes.
    int32_t repeat_due;
    memcpy(&repeat_due, data + (0x1bc - 0x118), 4);
    if (finished && repeat_due >= now) scheduled=repeat_due;
    if (enabled && scheduled >= now && now >= 0 && (!finished || repeat_due >= now)) {
#else
    if (enabled && !finished && scheduled >= now && now >= 0) {
#endif
        int64_t remaining = (int64_t)scheduled - now;
        if (remaining <= 86400000) {
            int32_t rounded = (int32_t)((remaining + 999) / 1000);
            if (*seconds < 0 || rounded < *seconds) *seconds = rounded;
        }
    }
    return true;
}

#ifdef R5K_GAMEPLAY_NATIVE
#include "native_discovery.h"
#endif

static void scan_map(const char *path) {
    if (strcmp(current_path, path)) {
        strcpy(current_path, path);
        entry_count = 0;
        scan_started = false;
    }
#ifdef R5K_GAMEPLAY_NATIVE
    uintptr_t server=0;
    if (*path && !scan_started && read_memory(image+0xff2838,&server,sizeof server) && server) {
        unsigned unresolved=0;
        if(!discover_reinforcements(server,&unresolved))return;
        scan_started=true;
        native_api->Log("Native reinforcement discovery: %u entries, %u unresolved triggers.",entry_count,unresolved);
    }
#else
    poll_scan();
    if (*path && !scan_started && !scan_process) {
        scan_started = true;
        if (!start_scan(path) && logger) logger(module, 1, "Could not start active mission scanner.");
    }
#endif
}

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
static void overlay_changed(const DK2ML_Option *option,void *user){
    (void)option;(void)user;
    WritePrivateProfileStringW(L"Overlay",L"Enabled",overlay_enabled?L"1":L"0",overlay_config);
}
static void draw_overlay_settings(void){
    void (*text)(const char*,...)=(void*)native_api->ResolveSymbol("ImGui::Text");
    bool (*checkbox)(const char*,bool*)=(void*)native_api->ResolveSymbol("ImGui::Checkbox");
    if(!text||!checkbox)return;
    r5k_settings_heading(native_api,text,"Reinforcements Warning",true);
    if(checkbox("Show reinforcement entry markers",&overlay_enabled))overlay_changed(NULL,NULL);
    text("Potential reinforcement entries and available countdowns.");
}
static void reset_module_settings(void){
 overlay_enabled=true;
 overlay_changed(NULL,NULL);
}
static const R5K_ResettableSettingsModule overlay_settings={
 {sizeof(R5K_ResettableSettingsModule),"Reinforcements Warning",draw_overlay_settings},reset_module_settings
};
static void overlay_map_loaded(const DK2ML_Event *event,void *user){
    (void)event;(void)user;
    current_path[0]=0;entry_count=0;scan_started=false;
}
int gameplay_overlay_init(const DK2ML_API *loader,const DK2ML_PluginInfo *info){
    (void)info;native_api=loader;
    if(!loader||loader->apiVersion<3||GetModuleHandleW(L"DK2ReinforcementOverlay.addon64"))return 1;
    if(!loader->GetGameVersion||loader->GetGameVersion()!=112){
        loader->Log("Reinforcements Warning: unsupported native layout; only 112 is currently audited. See PORTING_113.md.");
        return 1;
    }
    uintptr_t camera=(uintptr_t)loader->ResolveSymbol("GameClient::UpdateCamera");
    if(!camera||(uintptr_t)loader->ResolveSymbol("GameClient::ConvertMapToScreenCoords")!=camera-0x187f70+0x184d70||
       loader->GetFieldOffset("GameClient","m_state")!=0x7e208)return 1;
    image=camera-0x187f70;
    native_trigger_type=(uintptr_t)loader->ResolveSymbol("Trigger_Server::GetType");
    native_waypoints_type=(uintptr_t)loader->ResolveSymbol("Waypoints_Server::GetType");
    native_human_template_type=(uintptr_t)loader->ResolveSymbol("Human_Template::GetType");
    if(native_trigger_type!=image+0x2b91c0||native_waypoints_type!=image+0x2bb9f0||
       native_human_template_type!=image+0x1ee8a0)return 1;
    /* Validate every required render binding before registering settings or events. */
    void *render=resolve_marker_render(loader);
    if(!render)return 1;
    const wchar_t *dir=loader->GetConfigDir();if(!dir||wcslen(dir)+13>=MAX_PATH)return 1;
    swprintf(overlay_config,MAX_PATH,L"%lssettings.ini",dir);
    overlay_enabled=GetPrivateProfileIntW(L"Overlay",L"Enabled",1,overlay_config)!=0;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        (LPCWSTR)(uintptr_t)&gameplay_overlay_init,&module);
    logger=native_log;
    DK2ML_Option option={0};option.structSize=sizeof option;option.type=DK2ML_OPTION_HEADER;option.label="Reinforcements Warning";
    if(loader->AddOption(&option)!=DK2ML_OK)return 1;
    option.type=DK2ML_OPTION_BOOL;option.label="Show reinforcement entry markers";option.value=&overlay_enabled;
    option.tooltip="Show potential reinforcement entries and available live countdowns. Applies immediately.";option.onChange=overlay_changed;
    if(loader->AddOption(&option)!=DK2ML_OK||
       loader->PublishInterface("Rake5000.Settings.ReinforcementOverlay",R5K_SETTINGS_API_VERSION,&overlay_settings)!=DK2ML_OK||
       loader->Subscribe(DK2ML_EVENT_MAP_LOADED,overlay_map_loaded,NULL)!=DK2ML_OK||
       !install_marker_render(loader,render))return 1;
    loader->Log("Native Reinforcement Overlay ready; renders reinforcement entries in the game UI.");return 0;
}
void gameplay_overlay_shutdown(void){cleanup_overlay();}
#endif
