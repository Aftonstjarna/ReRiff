/* Engine-rendered experiment for the hash-pinned original x86 Game.exe.
 * Runs on the game's own menu callbacks and reads its existing input device. */
#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <wchar.h>
#include "game_layouts.h"

#define DllMain NotificationDllMain
#define ReRiffShowServerToastW NativeServerToastW
#include "../NativeLauncher/notification.c"
#undef ReRiffShowServerToastW
#undef DllMain

#ifndef RERIFF_VERSION
#define RERIFF_VERSION "development"
#ifndef RERIFF_DEVELOPMENT_BUILD
#define RERIFF_DEVELOPMENT_BUILD 1
#endif
#endif
#ifndef RERIFF_DEVELOPMENT_BUILD
#define RERIFF_DEVELOPMENT_BUILD 0
#endif
#define MENU_WIDE_(x) L##x
#define MENU_WIDE(x) MENU_WIDE_(x)

typedef void(__thiscall *ScreenFn)(void *, void *, void *);
typedef void(__thiscall *InputFn)(void *, int);
typedef void(__thiscall *TickFn)(void *);
typedef void(__thiscall *EnableFn)(void *, BYTE);
typedef void(__thiscall *ColourFn)(void *, int, const float *);
typedef void(__thiscall *RawTextFn)(void *, const WCHAR *);
typedef void(__thiscall *KeyTextFn)(void *, const char *);
typedef const char *(__thiscall *TitleFn)(void *);
typedef struct Settings {
    WCHAR external[2048], fallback[2048];
    BOOL only, enabled, skip_launcher;
} Settings;
static ScreenFn original_init, original_cleanup;
static InputFn original_input;
static TickFn original_tick, base_tick;
static EnableFn enable_input;
static RawTextFn raw_text;
static KeyTextFn key_text;
/* createRaw is cdecl. add/screen.add take an owning SSP by VALUE: their
 * native bodies read the object at [ebp+8], release it, and return with RET 4. */
typedef void *(__cdecl *CreateTextFn)(const WCHAR *, float, float, unsigned, int, int, float, BOOL,
                                      float, BOOL, BOOL);
typedef void(__thiscall *AddFn)(void *, void *);
typedef void(__thiscall *FocusFn)(void *, int);
static CreateTextFn create_text;
static AddFn add_item, add_screen, remove_screen;
static EnableFn menu_item;
static FocusFn set_focus;
typedef void *(__thiscall *SpriteFn)(void *, int, const float *, int, int);
typedef void(__thiscall *SpriteDefFn)(void *, unsigned);
typedef void(__thiscall *PositionFn)(void *, const float *);
static SpriteFn create_sprite;
typedef void *(__thiscall *BlankButtonFn)(void *, int, DWORD, const float *, const float *);
static BlankButtonFn create_blank_button;
static SpriteDefFn sprite_def, sprite_origin;
static PositionFn sprite_position;
static void **ui_instance;
static ColourFn original_colour;
static void *toggles[3][2];
typedef void *(__thiscall *ServerButtonSpriteFn)(void *, int, int, DWORD, const float *, int);
static ServerButtonSpriteFn server_button_sprite;
static const int toggle_actions[3] = {1, 4, 5};
#define SERVER_ACTION_COUNT 11
#define SERVER_ACTION_MAX 11
static const int server_action_order[SERVER_ACTION_COUNT] = {1, 2, 3, 4, 5, 6, 7, 9, 10, 8, 11};
static int server_action_index(int action) {
    for (int i = 0; i < SERVER_ACTION_COUNT; i++)
        if (server_action_order[i] == action)
            return i;
    return -1;
}
static void *server_rows[SERVER_ACTION_MAX + 1]; /* borrowed; the original screen owns every row */
static BYTE settings_visible, audio_visible;
static float server_row_width, server_row_height;
static WCHAR config_path[MAX_PATH], log_path[MAX_PATH];
static Settings pending, saved_settings;
static void *page_owner;
static BOOL server_page;
static unsigned input_trace_count;

static WCHAR heading[96] = L"Servers — applies after restart";
static volatile LONG installed;
static BOOL restarting, exiting;
static DWORD restart_started;
/* Defined with the culling controller after the photo camera; photo entry
 * uses it to generate the full strip range on demand. */
static void race_culling_prewarm(BYTE *base);
#include "../NativeLauncher/restart_protocol.h"
#define SERVERS_ID 1500
#define SERVER_ACTION_BASE 1500

#include "../NativeLauncher/logging.h"
#include "../NativeLauncher/error_dialog.h"
__declspec(dllexport) void __cdecl ReRiffShowError(const WCHAR *title, const WCHAR *text) {
    rr_show_error(NULL, title, text);
}
static void log_line(const char *line) {
    if (!rr_log_ini(config_path, L"engine_menu"))
        return;
    rr_log_append(log_path, "engine_menu", line);
}

/* Last-resort fault record. The normal log path takes a mutex and reads INI
 * files; this handler writes one bare line so a native access violation still
 * leaves the faulting RVA in the game log. */
static BOOL fatal_handler_installed;
static LONG WINAPI reriff_fatal_exception(EXCEPTION_POINTERS *info) {
    if (!info || !info->ExceptionRecord)
        return EXCEPTION_CONTINUE_SEARCH;
    DWORD code = info->ExceptionRecord->ExceptionCode;
    if (code != 0xC0000005 && code != 0xC00000FD && code != 0xC000001D && code != 0xC0000094 &&
        code != 0xC0000409)
        return EXCEPTION_CONTINUE_SEARCH;
    BYTE *base = (BYTE *)GetModuleHandleW(NULL);
    void *address = info->ExceptionRecord->ExceptionAddress;
    unsigned rva = (unsigned)((BYTE *)address - base);
    char line[256];
    snprintf(line, sizeof(line), "Fatal exception code=%08X address=%p rva=%08X.", (unsigned)code,
             address, rva);
    if (*log_path) {
        HANDLE file = CreateFileW(log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE) {
            DWORD written;
            WriteFile(file, line, (DWORD)strlen(line), &written, NULL);
            WriteFile(file, "\r\n", 2, &written, NULL);
            CloseHandle(file);
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

/* Refresh the readable label only after the managed side authenticated the
 * ReRiff UUID. Optional diagnostics must not initialize Steam or change login. */
__declspec(dllexport) void __cdecl ReRiffRefreshDiagnosticIdentity(void) {
    if (!*log_path || !rr_logging_ini(config_path))
        return;
    char header[3072];
    rr_diagnostic_header(log_path, header, sizeof(header));
    log_line(header);
}

static void load_settings(void) {
    WCHAR value[32];
    GetPrivateProfileStringW(L"server", L"external_url", L"", pending.external, 2048, config_path);
    GetPrivateProfileStringW(L"server", L"fallback_url", L"", pending.fallback, 2048, config_path);
    GetPrivateProfileStringW(L"server", L"external_only", L"false", value, 32, config_path);
    pending.only = !_wcsicmp(value, L"true") || !_wcsicmp(value, L"yes") || !wcscmp(value, L"1");
    GetPrivateProfileStringW(L"server", L"networking_enabled", L"true", value, 32, config_path);
    pending.enabled = _wcsicmp(value, L"false") && _wcsicmp(value, L"no") && wcscmp(value, L"0");
    GetPrivateProfileStringW(L"launcher", L"skip_launcher", L"false", value, 32, config_path);
    pending.skip_launcher =
        !_wcsicmp(value, L"true") || !_wcsicmp(value, L"yes") || !wcscmp(value, L"1");
    saved_settings = pending;
}

static BOOL save_legacy_settings(void) {
    WCHAR temp[MAX_PATH];
    if (wcslen(config_path) + 5 >= MAX_PATH)
        return FALSE;
    wcscpy(temp, config_path);
    wcscat(temp, L".tmp");
    if (!CopyFileW(config_path, temp, FALSE)) {
        if (GetLastError() != ERROR_FILE_NOT_FOUND)
            return FALSE;
        HANDLE file =
            CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file == INVALID_HANDLE_VALUE)
            return FALSE;
        CloseHandle(file);
    }
    BOOL ok = WritePrivateProfileStringW(L"server", L"external_url", pending.external, temp) &&
              WritePrivateProfileStringW(L"server", L"fallback_url", pending.fallback, temp) &&
              WritePrivateProfileStringW(L"server", L"external_only",
                                         pending.only ? L"true" : L"false", temp) &&
              WritePrivateProfileStringW(L"server", L"networking_enabled",
                                         pending.enabled ? L"true" : L"false", temp) &&
              WritePrivateProfileStringW(L"launcher", L"skip_launcher",
                                         pending.skip_launcher ? L"true" : L"false", temp);
    if (ok) {
        WritePrivateProfileStringW(NULL, NULL, NULL, temp);
        ok = MoveFileExW(temp, config_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        WritePrivateProfileStringW(NULL, NULL, NULL, config_path);
    }
    if (ok)
        saved_settings = pending;
    if (!ok)
        DeleteFileW(temp);
    return ok;
}

/* Stage each section in its actual owning INI. Routing server.ini.tmp cannot
 * find client.ini, so a mixed temporary file leaves the old client value ahead. */
static BOOL save_settings(void) {
    WCHAR client[MAX_PATH], routed[32768];
    const WCHAR *owner = rr_config_path(config_path, L"launcher", routed);
    if (owner == config_path)
        return save_legacy_settings();
    if (wcslen(owner) + 12 >= MAX_PATH || wcslen(config_path) + 5 >= MAX_PATH)
        return FALSE;
    wcscpy(client, owner);
    WCHAR server_temp[MAX_PATH], client_temp[MAX_PATH], rollback[MAX_PATH];
    _snwprintf(server_temp, MAX_PATH, L"%ls.tmp", config_path);
    _snwprintf(client_temp, MAX_PATH, L"%ls.tmp", client);
    _snwprintf(rollback, MAX_PATH, L"%ls.rollback", client);
    BOOL existed = GetFileAttributesW(client) != INVALID_FILE_ATTRIBUTES, ok = FALSE,
         committed = FALSE;
    if (existed && !CopyFileW(client, rollback, FALSE))
        return FALSE;
    const WCHAR *from[2] = {config_path, client}, *to[2] = {server_temp, client_temp};
    for (int i = 0; i < 2; i++)
        if (!CopyFileW(from[i], to[i], FALSE)) {
            if (GetLastError() != ERROR_FILE_NOT_FOUND)
                goto done;
            HANDLE file = CreateFileW(to[i], GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                                      FILE_ATTRIBUTE_NORMAL, NULL);
            if (file == INVALID_HANDLE_VALUE)
                goto done;
            CloseHandle(file);
        }
    if (!WritePrivateProfileStringW(L"server", L"external_url", pending.external, server_temp) ||
        !WritePrivateProfileStringW(L"server", L"fallback_url", pending.fallback, server_temp) ||
        !WritePrivateProfileStringW(L"server", L"external_only", pending.only ? L"true" : L"false",
                                    server_temp) ||
        !WritePrivateProfileStringW(L"server", L"networking_enabled",
                                    pending.enabled ? L"true" : L"false", server_temp) ||
        !WritePrivateProfileStringW(L"launcher", L"skip_launcher",
                                    pending.skip_launcher ? L"true" : L"false", client_temp))
        goto done;
    WritePrivateProfileStringW(NULL, NULL, NULL, server_temp);
    WritePrivateProfileStringW(NULL, NULL, NULL, client_temp);
    if (!MoveFileExW(client_temp, client, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        goto done;
    committed = TRUE;
    if (!MoveFileExW(server_temp, config_path,
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        if (existed) {
            if (!MoveFileExW(rollback, client, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                log_line("Settings rollback failed; previous client INI retained in "
                         "client.ini.rollback.");
        } else
            DeleteFileW(client);
        goto done;
    }
    ok = TRUE;
    saved_settings = pending;
done:
    WritePrivateProfileStringW(NULL, NULL, NULL, client);
    WritePrivateProfileStringW(NULL, NULL, NULL, config_path);
    DeleteFileW(server_temp);
    DeleteFileW(client_temp);
    if (ok || !committed)
        DeleteFileW(rollback);
    return ok;
}

static BOOL restart_game(void) {
    Toast target;
    ZeroMemory(&target, sizeof(target));
    EnumWindows(find_game, (LPARAM)&target);
    if (!target.game)
        return FALSE;
    WCHAR name[96];
    DWORD pid = GetCurrentProcessId();
    restart_event_name(name, 96, pid, FALSE);
    HANDLE request = OpenEventW(EVENT_MODIFY_STATE, FALSE, name);
    if (!request) {
        request = CreateEventW(NULL, TRUE, FALSE, name);
        restart_event_name(name, 96, pid, TRUE);
        HANDLE ready = CreateEventW(NULL, TRUE, FALSE, name);
        WCHAR folder[MAX_PATH], launcher[MAX_PATH];
        DWORD count = GetModuleFileNameW(NULL, folder, MAX_PATH);
        WCHAR *slash = count && count < MAX_PATH ? wcsrchr(folder, L'\\') : NULL;
        if (!request || !ready || !slash || ((size_t)(slash - folder) + 24 >= MAX_PATH)) {
            if (request)
                CloseHandle(request);
            if (ready)
                CloseHandle(ready);
            return FALSE;
        }
        slash[1] = 0;
        wcscpy(launcher, folder);
        wcscat(launcher, L"ReRiff-Launcher.exe");
        /* Keep the original argument quoting and Steam environment. */
        static WCHAR command[32768];
        int used = _snwprintf(command, 32768, L"\"%ls\" --restart-game %lu --skip-launcher -- %ls",
                              launcher, (unsigned long)pid, GetCommandLineW());
        STARTUPINFOW start;
        PROCESS_INFORMATION child;
        ZeroMemory(&start, sizeof(start));
        start.cb = sizeof(start);
        start.dwFlags = STARTF_USESHOWWINDOW;
        start.wShowWindow = SW_HIDE;
        BOOL started =
            used > 0 && used < 32768 &&
            CreateProcessW(launcher, command, NULL, NULL, FALSE, 0, NULL, folder, &start, &child);
        if (started) {
            CloseHandle(child.hThread);
            CloseHandle(child.hProcess);
        }
        BOOL armed = started && WaitForSingleObject(ready, 5000) == WAIT_OBJECT_0;
        CloseHandle(ready);
        if (!armed) {
            CloseHandle(request);
            return FALSE;
        }
    }
    BOOL ok = SetEvent(request) && PostMessageW(target.game, WM_CLOSE, 0, 0);
    if (!ok)
        ResetEvent(request);
    CloseHandle(request);
    return ok;
}
static BOOL (*request_restart)(void) = restart_game;
static BOOL exit_game(void) {
    Toast target;
    ZeroMemory(&target, sizeof(target));
    EnumWindows(find_game, (LPARAM)&target);
    return target.game && PostMessageW(target.game, WM_CLOSE, 0, 0);
}
static BOOL (*request_exit)(void) = exit_game;

/* Per-frame MRU cache of committed readable ranges. VirtualQuery is the
 * expensive part of readable(); a range is only trusted on the thread that
 * reset the cache, and race_culling_frame() clears it every frame so a page
 * the game unmapped is re-verified instead of trusted from the last frame. */
#define READABLE_CACHE_MAX 16
typedef struct {
    uintptr_t base, end;
} ReadableRange;
static ReadableRange readable_cache[READABLE_CACHE_MAX];
static unsigned readable_cache_count;
static DWORD readable_cache_thread;
static BOOL readable_cache_thread_set;
static void readable_cache_reset(void) {
    readable_cache_count = 0;
    readable_cache_thread = GetCurrentThreadId();
    readable_cache_thread_set = TRUE;
}

static BOOL readable(const void *p, size_t count) {
    if (!p)
        return FALSE;
    uintptr_t address = (uintptr_t)p, remaining = count;
    BOOL cached = readable_cache_thread_set && GetCurrentThreadId() == readable_cache_thread;
    while (remaining) {
        uintptr_t start = 0, end = 0;
        BOOL found = FALSE;
        if (cached) {
            for (unsigned i = 0; i < readable_cache_count; i++) {
                if (address >= readable_cache[i].base && address < readable_cache[i].end) {
                    ReadableRange hit = readable_cache[i];
                    if (i)
                        memmove(&readable_cache[1], &readable_cache[0], i * sizeof(ReadableRange));
                    readable_cache[0] = hit;
                    start = hit.base;
                    end = hit.end;
                    found = TRUE;
                    break;
                }
            }
        }
        if (!found) {
            MEMORY_BASIC_INFORMATION info;
            if (!VirtualQuery((const void *)address, &info, sizeof(info)) ||
                info.State != MEM_COMMIT || (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
                return FALSE;
            start = (uintptr_t)info.BaseAddress;
            end = start + info.RegionSize;
            if (address < start || address >= end)
                return FALSE;
            if (cached) {
                if (readable_cache_count < READABLE_CACHE_MAX)
                    readable_cache_count++;
                unsigned shift = readable_cache_count - 1;
                if (shift)
                    memmove(&readable_cache[1], &readable_cache[0], shift * sizeof(ReadableRange));
                readable_cache[0].base = start;
                readable_cache[0].end = end;
            }
        }
        uintptr_t available = end - address;
        if (!available)
            return FALSE;
        if (available >= remaining)
            return TRUE;
        address = end;
        remaining -= available;
    }
    return TRUE;
}

/* Set while track retention is active; the D3D9 state hook below then forces
 * two-sided rendering so ramp backs, wall backs and the road underside stay
 * visible in free look and photo mode. */
static BOOL reriff_two_sided;

#include "postfx.h"

static void show_item(void *item, BYTE visible) {
    if (readable(item, 404))
        ((EnableFn)(*(void ***)item)[3])(item, visible);
}
static void focus_row(void *menu, int id) {
    void *screen = ((void **)menu)[46];
    if (readable(screen, 16))
        set_focus(screen, id);
}
static void *item_text(void *menu, int id) {
    return page_owner == menu && id >= 0 && id <= SERVER_ACTION_MAX ? server_rows[id] : NULL;
}
static void keep_servers_available(void *menu) {
    if (!server_page || page_owner != menu)
        return;
    DWORD mask = ((const RrUiMenu *)menu)->screen->input_mask;
    if (!mask)
        return;
    for (int id = 1; id <= SERVER_ACTION_MAX; id++) {
        void *row = server_rows[id];
        /* Never clear a live mouse/controller interaction latch each frame. */
        if (readable(row, 404)) {
            RrUiItem *it = (RrUiItem *)row;
            if ((it->flags & 1U) && it->input_mask != mask) {
                enable_input(row, TRUE);
                it->input_mask = mask;
            }
        }
    }
}

static void toggle_visibility(BYTE visible) {
    for (int i = 0; i < 3; i++)
        for (int part = 0; part < 2; part++)
            show_item(toggles[i][part], visible);
}
static void update_toggles(void *menu) {
    const BOOL values[3] = {pending.skip_launcher, pending.only, !pending.enabled};
    for (int i = 0; i < 3; i++) {
        void *bar = toggles[i][0], *knob = toggles[i][1];
        if (!bar || !knob)
            continue;
        BOOL on = values[i];
        /* Original gaGraphicsOptions.setTogglebarVars: assets 74/75,
         * right/left origin, bar-width displacement and 25*scale inset. */
        sprite_def(knob, on ? 74 : 75);
        sprite_origin(knob, on ? 5 : 3);
        float pos[2] = {((float *)bar)[8], ((float *)bar)[9]}, scale = ((float *)menu)[15];
        if (!on)
            pos[0] -= ((float *)bar)[12] * scale;
        pos[0] += (on ? -25.0f : 25.0f) * scale;
        sprite_position(knob, pos);
    }
}
static BOOL graphics_scroll_wheel(int delta);
static BOOL main_scroll_wheel(int delta);
static BOOL menu_overlay_active(void);
static BOOL picker_search_message(HWND window, UINT message, WPARAM key, LPARAM flags);
static BOOL text_entry_message(HWND window, UINT message, WPARAM key, LPARAM flags);
static void text_input_attach_queue(HWND window);
#include "settings_scroll.h"
#include "save_prompt.h"
#include "text_entry.h"
#include "steam_keyboard.h"
static void server_save_prompt_result(void *menu, int choice);
static BOOL prestige_prompt_intercept(void *menu, int selection);

static void __thiscall hook_colour(void *menu, int id, const float *colour) {
    original_colour(menu, id, colour);
    if (!server_page || page_owner != menu)
        return;
    /* Native Graphics leaves the standalone thumb artwork uncoloured.
     * setColour replaces mesh vertex colours, including its grey shading. */
    for (int i = 0; i < 3; i++)
        if (id == SERVER_ACTION_BASE + toggle_actions[i]) {
            void *bar = toggles[i][0];
            if (bar)
                ((void(__thiscall *)(void *, const float *))(*(void ***)bar)[4])(bar, colour);
        }
}

static void render(void *menu);
static void __thiscall hook_tick(void *menu) {
    save_prompt_tick(menu);
    postfx_frame();
    if (restarting && GetTickCount() - restart_started > 15000) {
        WCHAR name[96];
        restart_event_name(name, 96, GetCurrentProcessId(), FALSE);
        HANDLE request = OpenEventW(EVENT_MODIFY_STATE, FALSE, name);
        if (request) {
            ResetEvent(request);
            CloseHandle(request);
        }
        restarting = FALSE;
        wcscpy(heading, L"Saved — restart canceled; game still running");
        log_line("Save and restart: game did not close; request canceled.");
        render(menu);
    }
    prepare_scroll(menu);
    BOOL navigating = !(server_page && server_native_navigation) &&
                      navigate_direction(menu, direction_input(), GetTickCount());
    dispatching_menu = TRUE;
    if (!navigating) {
        if (active_list(menu)) {
            /* The original options tick runs audio-slider hit tests and drag
             * latches even on the root page. A scrolling root uses the same
             * base menu dispatch as Servers; Audio retains the original tick. */
            if (!server_page) {
                *((BYTE *)menu + 392) = 0;
                *((BYTE *)menu + 393) = 0;
            }
            keep_servers_available(menu);
            base_tick(menu);
        } else
            original_tick(menu);
    }
    dispatching_menu = FALSE;
    sync_scroll(menu);
    attach_scroll_window();
    keep_servers_available(menu);
}

static void leave_server_page(void *menu) {
    for (int id = 1; id <= SERVER_ACTION_MAX; id++)
        show_item(server_rows[id], FALSE);
    toggle_visibility(FALSE);
    show_item(((void **)menu)[67], settings_visible);
    show_item(((void **)menu)[83], audio_visible);
    server_page = FALSE;
    InterlockedExchange(&scroll_delta, 0);
    InterlockedExchange(&scroll_requested, -1);
    root_first = 0;
    logical_selection = 0;
    pending_focus = SERVERS_ID;
    layout_scroll(menu);
    if (!dispatching_menu) {
        prepare_scroll(menu);
        apply_pending_focus(menu);
    }
}

static void render(void *menu) {
    static const WCHAR *labels[SERVER_ACTION_MAX + 1] = {L"",
                                                         L"SKIP LAUNCHER",
                                                         L"PRIMARY SERVER",
                                                         L"SECONDARY SERVER",
                                                         L"PRIMARY SERVER ONLY",
                                                         L"SINGLEPLAYER",
                                                         L"SAVE SETTINGS",
                                                         L"RELOAD SAVED SETTINGS",
                                                         L"SAVE AND RESTART",
                                                         L"RETURN WITHOUT SAVING",
                                                         L"SAVE AND RETURN",
                                                         L"SAVE AND EXIT"};
    for (int id = 1; id <= SERVER_ACTION_MAX; id++) {
        void *text = item_text(menu, id);
        if (!text)
            continue;
        raw_text(text, labels[id]);
        /* replaceTextRaw recomputes glyph bounds. Keep the original Settings
         * hit area so clicking the switch also activates its labelled row. */
        ((float *)text)[12] = server_row_width;
        ((float *)text)[13] = server_row_height;
    }
    void *title = ((void **)menu)[36];
    if (readable(title, 484)) {
        if (server_page)
            raw_text(title, heading);
        else {
            TitleFn get_title = (TitleFn)(*(void ***)menu)[13];
            key_text(title, get_title(menu));
        }
    }
    layout_scroll(menu);
    keep_servers_available(menu);
}

static void *make_row(void *parent, BOOL screen, int id, float x, float y, float width,
                      float height, BOOL visible) {
    BOOL toggle = id == 1501 || id == 1504 || id == 1505;
    void *row = create_text(id == SERVERS_ID ? L"Servers" : L"", toggle ? x - width * 0.5f : x, y,
                            3, toggle ? 0 : 1, 0, -1.0f, FALSE, -1.0f, FALSE, TRUE);
    if (!row)
        return NULL;
    ((int *)row)[2] = id;
    ((int *)row)[15] = 100;
    menu_item(row, TRUE);
    static const float normal[4] = {1, 1, 1, 0.9f};
    ((void(__thiscall *)(void *, const float *))(*(void ***)row)[4])(row, normal);
    ((float *)row)[12] = width;
    ((float *)row)[13] = height;
    show_item(row, visible);
    /* Match ILSpy toItem and native add's consuming SSP argument. */
    ((int *)row)[1]++;
    (screen ? add_screen : add_item)(parent, row);
    return row;
}
static BOOL make_toggles(void *menu, void *screen, float x, float width, float height) {
    if (!readable(ui_instance, sizeof(void *)) || !*ui_instance || !server_button_sprite)
        return FALSE;
    for (int i = 0; i < 3; i++) {
        void *text = server_rows[toggle_actions[i]];
        float pos[2] = {x + width * 0.5f, ((float *)text)[9]};
        for (int part = 0; part < 2; part++) {
            /* Vanilla creates a button bar and a separate plain thumb. */
            void *item = part ? create_sprite(*ui_instance, 74, pos, 0, -1)
                              : server_button_sprite(*ui_instance, 73, -1, 0, pos, 5);
            if (!item)
                return FALSE;
            toggles[i][part] = item;
            if (!part) {
                /* Fullscreen bar uses frame 1 for every interaction state. */
                ((int *)item)[18] = 0;
                ((int *)item)[38] = 1;
                ((int *)item)[39] = 1;
                ((int *)item)[40] = 1;
            }
            ((void(__thiscall *)(void *, const float *))(*(void ***)item)[9])(
                item, (const float *)menu + 14);
            /* Retain the original constructor defaults for both visuals. */
            static const float normal[4] = {1, 1, 1, 0.9f};
            if (!part)
                ((void(__thiscall *)(void *, const float *))(*(void ***)item)[4])(item, normal);
            menu_item(item, FALSE);
            enable_input(item, FALSE);
            show_item(item, FALSE);
            ((int *)item)[1]++;
            add_screen(screen, item);
        }
        /* The whole labelled row accepts mouse/controller activation. The
         * original toggle graphics cannot steal focus or dispatch a second click. */
        ((float *)text)[12] = width;
        ((float *)text)[13] = height;
    }
    return TRUE;
}
static void __thiscall hook_init(void *menu, void *screen, void *lower) {
    original_init(menu, screen, lower);
    page_owner = menu;
    server_page = FALSE;
    input_trace_count = 0;
    ZeroMemory(server_rows, sizeof(server_rows));
    ZeroMemory(toggles, sizeof(toggles));
    /* Original gaOptionsMenu.initScreens omits Graphics (row 0) outside
     * the front end. Keep those race-pause settings entirely native. */
    if (!((void **)menu)[68]) {
        page_owner = NULL;
        return;
    }
    void *group = ((void **)menu)[67], *ui = ((void **)menu)[46], *sample = NULL;
    for (int id = 0; id < 5 && !sample; id++)
        sample = ((void **)menu)[68 + id];
    if (!readable(group, 404) || !readable(ui, 16) || !readable(sample, 484)) {
        log_line("Settings menu has no supported row layout; Servers entry not added.");
        return;
    }
    float x = ((float *)sample)[8];
    float gap = ((float *)menu)[66], width = ((float *)sample)[12],
          row_height = ((float *)sample)[13];
    server_row_width = width;
    server_row_height = row_height;
    /* Submenu positions are laid out at the original Settings row interval. */
    for (int id = 1; id <= SERVER_ACTION_MAX; id++) {
        if (server_action_index(id) < 0)
            continue;
        server_rows[id] = make_row(ui, TRUE, SERVER_ACTION_BASE + id, x,
                                   ((float *)sample)[9] + (id - 1) * gap, width, row_height, FALSE);
        if (!server_rows[id]) {
            log_line("Could not create complete Servers page; original Settings retained.");
            return;
        }
    }
    if (!make_toggles(menu, ui, x, width, row_height)) {
        log_line("Could not create native fullscreen toggles; original Settings retained.");
        return;
    }
    server_rows[0] =
        make_row(group, FALSE, SERVERS_ID, x, ((float *)sample)[9], width, row_height, FALSE);
    if (server_rows[0] && !init_scroll(menu, sample)) {
        show_item(server_rows[0], FALSE);
        log_line("Could not initialize Settings scrolling.");
        return;
    }
    if (server_rows[0] && !connect_server_navigation())
        log_line("Could not attach native Servers direction handling.");
    log_line(server_rows[0] ? "Native Settings initialized; Servers added; Friends unchanged."
                            : "Could not add Servers row.");
}
static void __thiscall hook_cleanup(void *menu, void *screen, void *lower) {
    if (page_owner == menu) {
        /* gaMenu can retain its screen across visits. Remove screen-owned
         * controls explicitly so re-entry cannot leave duplicate IDs behind. */
        cleanup_scroll(menu);
        void *ui = ((void **)menu)[46];
        for (int id = 1; id <= SERVER_ACTION_MAX; id++)
            if (server_rows[id]) {
                ((int *)server_rows[id])[1]++;
                remove_screen(ui, server_rows[id]);
            }
        for (int i = 0; i < 3; i++)
            for (int part = 0; part < 2; part++)
                if (toggles[i][part]) {
                    ((int *)toggles[i][part])[1]++;
                    remove_screen(ui, toggles[i][part]);
                }
        server_page = FALSE;
        page_owner = NULL;
        ZeroMemory(server_rows, sizeof(server_rows));
        ZeroMemory(toggles, sizeof(toggles));
    }
    original_cleanup(menu, screen, lower);
}

static int server_text_slot;
static BOOL server_text_valid(const WCHAR *text) {
    if (!*text)
        return TRUE;
    unsigned prefix = !_wcsnicmp(text, L"https://", 8)  ? 8
                      : !_wcsnicmp(text, L"http://", 7) ? 7
                                                        : 0;
    if (!prefix || !text[prefix] || text[prefix] == '/' || text[prefix] == '?' ||
        text[prefix] == '#')
        return FALSE;
    for (const WCHAR *p = text; *p; p++)
        if (*p <= 32 || *p == 127)
            return FALSE;
    return TRUE;
}
static void server_text_result(void *menu, const WCHAR *text) {
    if (menu != page_owner || !server_page || !server_text_valid(text))
        return;
    WCHAR *target = server_text_slot == 2 ? pending.external : pending.fallback;
    wcsncpy(target, text, 2047);
    target[2047] = 0;
    wcscpy(heading, L"Address edited — Save to apply");
    render(menu);
}
static void __thiscall hook_input(void *menu, int selection) {
    if (text_entry_busy())
        return;
    if (restarting || exiting)
        return;
    if (prestige_prompt_intercept(menu, selection))
        return;
    if (page_owner == menu && !server_page && ((int *)menu)[62] == 0 && selection >= 0 &&
        selection < 5) {
        /* These latches belong only to Audio. The original handler rejects
         * every root selection if either stale latch remains set. */
        *((BYTE *)menu + 392) = 0;
        *((BYTE *)menu + 393) = 0;
        if (input_trace_count++ < 64) {
            char event[192];
            snprintf(event, sizeof(event),
                     "Settings activate id=%d focus=%d viewport=%d transition=%d", selection,
                     ((int *)menu)[11], root_first, ((int *)menu)[102]);
            log_line(event);
        }
    }
    if (!server_page || page_owner != menu) {
        if (selection != SERVERS_ID || page_owner != menu || !server_rows[0] ||
            ((int *)menu)[62] != 0 || ((int *)menu)[102] != 0 ||
            !(((const RrUiItem *)server_rows[0])->flags & 1U)) {
            original_input(menu, selection);
            return;
        }
        void *group = ((void **)menu)[67], *audio = ((void **)menu)[83];
        settings_visible = readable(group, 404) ? ((const RrUiItem *)group)->flags & 1U : 0;
        audio_visible = readable(audio, 404) ? ((const RrUiItem *)audio)->flags & 1U : 0;
        show_item(group, FALSE);
        show_item(audio, FALSE);
        load_settings();
        server_page = TRUE;
        page_first = 0;
        logical_selection = 0;
        pending_focus = SERVER_ACTION_BASE + 1;
        InterlockedExchange(&scroll_delta, 0);
        InterlockedExchange(&scroll_requested, -1);
        for (int id = 1; id <= SERVER_ACTION_MAX; id++)
            show_item(server_rows[id], TRUE);
        toggle_visibility(TRUE);
        wcscpy(heading, L"Servers — applies after restart");
        render(menu);
        if (!dispatching_menu) {
            prepare_scroll(menu);
            apply_pending_focus(menu);
        }
        log_line("Native Settings > Servers opened.");
        return;
    }
    if (selection == 2000 && memcmp(&pending, &saved_settings, sizeof(pending))) {
        if (!save_prompt_begin(menu, server_save_prompt_result))
            log_line("Cannot show native save prompt; server settings left open.");
        return;
    }
    if (selection != 2000) {
        selection -= SERVER_ACTION_BASE;
        int index = server_action_index(selection);
        if (index < 0)
            return;
        if (scroll_ready && (index < page_first || index >= page_first + visible_rows))
            return;
    }
    switch (selection) {
    case 1:
        pending.skip_launcher = !pending.skip_launcher;
        wcscpy(heading, pending.skip_launcher ? L"Skip launcher enabled — Save to apply"
                                              : L"Show launcher enabled — Save to apply");
        break;
    case 2:
    case 3:
        server_text_slot = selection;
        text_entry_begin(menu, selection == 2 ? L"PRIMARY SERVER" : L"SECONDARY SERVER",
                         selection == 2 ? pending.external : pending.fallback, server_text_result,
                         server_text_valid);
        break;
    case 4:
        pending.only = !pending.only;
        break;
    case 5:
        pending.enabled = !pending.enabled;
        wcscpy(heading, pending.enabled ? L"Servers enabled — singleplayer if neither responds"
                                        : L"Singleplayer on — addresses retained; Save to apply");
        break;
    case 6:
    case 10:
        if (save_settings()) {
            wcscpy(heading, L"Saved — restart game to apply");
            if (selection == 10)
                leave_server_page(menu);
            log_line("Server settings saved; active endpoint unchanged.");
        } else {
            wcscpy(heading, L"Save failed — original settings retained");
            log_line("Server settings save failed.");
        }
        break;
    case 7:
        load_settings();
        wcscpy(heading, L"Reloaded — applies after restart");
        break;
    case 8:
        if (!save_settings()) {
            wcscpy(heading, L"Save failed — game not restarted");
            log_line("Save and restart: save failed.");
        } else if (request_restart()) {
            restarting = TRUE;
            restart_started = GetTickCount();
            wcscpy(heading, L"Saved — restarting game...");
            log_line("Save and restart requested.");
        } else {
            wcscpy(heading, L"Saved — could not restart game");
            log_line("Save and restart: handoff failed; game left running.");
        }
        break;
    case 11:
        if (!save_settings()) {
            wcscpy(heading, L"Save failed — game left running");
            log_line("Save and exit: save failed.");
        } else if (request_exit()) {
            exiting = TRUE;
            wcscpy(heading, L"Saved — exiting game...");
            log_line("Save and exit requested through the native window close path.");
        } else {
            wcscpy(heading, L"Saved — could not close game");
            log_line("Save and exit: native close request failed.");
        }
        break;
    case 9:
    case 2000:
        leave_server_page(menu);
        break;
    default:
        return; /* Do not forward page selections into gameplay/quit handlers. */
    }
    render(menu);
}

static void server_save_prompt_result(void *menu, int choice) {
    if (choice < 0)
        return;
    if (choice && !save_settings()) {
        wcscpy(heading, L"Save failed — settings left open");
        render(menu);
        return;
    }
    if (!choice)
        load_settings();
    leave_server_page(menu);
}

static BYTE *verified_relocations;
static DWORD verified_relocations_size, verified_image_size, verified_preferred_base;
static BOOL supported_file(const WCHAR *path) {
    static const char expected[] =
        "2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2";
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    HCRYPTPROV provider = 0;
    HCRYPTHASH hash = 0;
    BOOL ok = FALSE;
    BYTE buffer[32768], digest[32];
    DWORD count, size = 32;
    char hex[65];
    LARGE_INTEGER bytes;
    if (GetFileSizeEx(file, &bytes) && bytes.QuadPart == 8635392 &&
        CryptAcquireContextW(&provider, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) &&
        CryptCreateHash(provider, CALG_SHA_256, 0, 0, &hash)) {
        BOOL reading = TRUE;
        for (;;) {
            if (!ReadFile(file, buffer, sizeof(buffer), &count, NULL)) {
                reading = FALSE;
                break;
            }
            if (!count)
                break;
            if (!CryptHashData(hash, buffer, count, 0)) {
                reading = FALSE;
                break;
            }
        }
        if (reading && CryptGetHashParam(hash, HP_HASHVAL, digest, &size, 0)) {
            for (int i = 0; i < 32; i++)
                snprintf(hex + i * 2, 3, "%02x", digest[i]);
            ok = !strcmp(hex, expected);
        }
    }
    if (hash)
        CryptDestroyHash(hash);
    if (provider)
        CryptReleaseContext(provider, 0);
    if (ok && !verified_relocations) {
        /* .reloc is discardable: Windows can unmap it after loading the game.
         * Read the original relocation records from this same hash-verified handle. */
        HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY, 0, 0, NULL);
        BYTE *raw = mapping ? MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0) : NULL;
        if (raw) {
            IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)raw;
            IMAGE_NT_HEADERS32 *nt = (IMAGE_NT_HEADERS32 *)(raw + dos->e_lfanew);
            IMAGE_DATA_DIRECTORY reloc =
                nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
            IMAGE_SECTION_HEADER *sections = IMAGE_FIRST_SECTION(nt);
            for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++) {
                IMAGE_SECTION_HEADER *section = sections + i;
                if (reloc.VirtualAddress < section->VirtualAddress)
                    continue;
                DWORD offset = reloc.VirtualAddress - section->VirtualAddress;
                if (offset > section->SizeOfRawData ||
                    reloc.Size > section->SizeOfRawData - offset ||
                    section->PointerToRawData > (DWORD)bytes.QuadPart ||
                    offset > (DWORD)bytes.QuadPart - section->PointerToRawData ||
                    reloc.Size > (DWORD)bytes.QuadPart - section->PointerToRawData - offset)
                    continue;
                verified_relocations = HeapAlloc(GetProcessHeap(), 0, reloc.Size);
                if (verified_relocations) {
                    memcpy(verified_relocations, raw + section->PointerToRawData + offset,
                           reloc.Size);
                    verified_relocations_size = reloc.Size;
                    verified_image_size = nt->OptionalHeader.SizeOfImage;
                    verified_preferred_base = nt->OptionalHeader.ImageBase;
                }
                break;
            }
            UnmapViewOfFile(raw);
        }
        if (mapping)
            CloseHandle(mapping);
    }
    CloseHandle(file);
    return ok;
}

static volatile LONG vsync_enabled __attribute__((used)) = 1;
static volatile LONG vsync_fps_cap;
static volatile LONG vsync_override;
static BOOL vsync_installed;
static BOOL vsync_needs_reset(void);
static int vsync_get_framerate_limit(void);
static void vsync_set_framerate_limit(int limit);
static BOOL vsync_apply_reset(void);

#include "antialiasing.h"
#include "display_modes.h"
static void cjk_direct_refresh(void);
#include "picker_alphabet.h"
static BOOL picker_search_before(void *menu);
static void picker_search_after(void *menu);
static void picker_search_forget(void *menu);
static void picker_random_tick(void *menu);
static void picker_random_forget(void *menu);
static volatile LONG picker_random_request;
#include "ui_scale.h"
#include "picker_search.h"
#include "picker_random.h"
#include "ui_item_helpers.h"
#include "ui_scale_slider.h"
#include "graphics_aa_menu.h"
#include "car_fallback.h"
#include "main_branding.h"

/* The supported PE's HIGHLOW relocation table identifies absolute operands.
 * Compare exact instructions and their expected relocated value; never mask bytes. */
static BOOL relocated_entry_matches(BYTE *base, uintptr_t address, DWORD rva, const BYTE *expected,
                                    size_t length, size_t operand) {
    /* CLR may normalize the live PE header. Its preferred base/directory are
     * file metadata, not runtime identity checks: use the same verified source
     * as the relocation records, then compare every live instruction byte. */
    if (!verified_relocations || verified_preferred_base != 0x400000 || operand + 4 > length ||
        rva >= verified_image_size || length > verified_image_size - rva ||
        !readable(base + rva, length))
        return FALSE;
    BYTE *records = verified_relocations;
    DWORD record_size = verified_relocations_size;
    DWORD offset = 0;
    BOOL found = FALSE;
    while (offset < record_size) {
        if (record_size - offset < sizeof(IMAGE_BASE_RELOCATION))
            return FALSE;
        IMAGE_BASE_RELOCATION *block = (IMAGE_BASE_RELOCATION *)(records + offset);
        if (block->SizeOfBlock < 8 || block->SizeOfBlock > record_size - offset ||
            (block->SizeOfBlock & 1))
            return FALSE;
        WORD *entries = (WORD *)(block + 1);
        DWORD count = (block->SizeOfBlock - 8) / 2;
        for (DWORD j = 0; j < count; j++)
            if ((entries[j] >> 12) == IMAGE_REL_BASED_HIGHLOW &&
                block->VirtualAddress + (entries[j] & 4095) == rva + operand)
                found = TRUE;
        offset += block->SizeOfBlock;
    }
    if (!found)
        return FALSE;
    DWORD original;
    memcpy(&original, expected + operand, 4);
    DWORD relocated = original + (DWORD)(address - verified_preferred_base);
    return !memcmp(base + rva, expected, operand) && !memcmp(base + rva + operand, &relocated, 4) &&
           !memcmp(base + rva + operand + 4, expected + operand + 4, length - operand - 4);
}

static BOOL guard_refused(int line) {
    char message[320];
    snprintf(message, sizeof(message),
             "Menu guard failed at engine_menu.c:%d; build=" RERIFF_VERSION
             "; original relocation bytes=%lu.",
             line, (unsigned long)verified_relocations_size);
    log_line(message);
    BYTE *base = (BYTE *)GetModuleHandleW(NULL);
    if (readable(base, sizeof(IMAGE_DOS_HEADER))) {
        IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
        if (dos->e_magic == IMAGE_DOS_SIGNATURE && dos->e_lfanew > 0 &&
            readable(base + dos->e_lfanew, sizeof(IMAGE_NT_HEADERS32))) {
            IMAGE_NT_HEADERS32 *nt = (IMAGE_NT_HEADERS32 *)(base + dos->e_lfanew);
            snprintf(
                message, sizeof(message),
                "Live PE magic=%04x, base field=%08lx; verified file base=%08lx, image bytes=%lu.",
                nt->OptionalHeader.Magic, (unsigned long)nt->OptionalHeader.ImageBase,
                (unsigned long)verified_preferred_base, (unsigned long)verified_image_size);
            log_line(message);
        }
    }
    if (readable(base + 0x50af0, 16)) {
        strcpy(message, "Live RVA 00050af0:");
        size_t cursor = strlen(message);
        for (int i = 0; i < 16; i++)
            cursor += (size_t)snprintf(message + cursor, sizeof(message) - cursor, " %02x",
                                       base[0x50af0 + i]);
        log_line(message);
    }
    return FALSE;
}

/* All addresses are RVAs from original bytes, not Ghidra's inferred prototypes. */
static BOOL validate_image_at(BYTE *base, uintptr_t address_base) {
    if (!validate_main_branding(base, address_base))
        return guard_refused(__LINE__);
    static const BYTE base_tick_start[] = {0xff, 0x25};
    if (!readable(base + 0x7a56d0, 4) ||
        *(DWORD *)(base + 0x7a56d0) != (DWORD)(address_base + 0x2e28f0) ||
        !readable(base + 0x2e28f0, 6) || memcmp(base + 0x2e28f0, base_tick_start, 2) ||
        *(DWORD *)(base + 0x2e28f2) != (DWORD)(address_base + 0x7a5734))
        return guard_refused(__LINE__);
    if (!readable(base + 0x7a5740, 37 * sizeof(void *)) ||
        *(DWORD *)(base + 0x7a5740) != (DWORD)(address_base + 0x2e50e0))
        return guard_refused(__LINE__);
    if (!readable(base + 0x2e50e0, 6) || memcmp(base + 0x2e50e0, base_tick_start, 2) ||
        *(DWORD *)(base + 0x2e50e2) != (DWORD)(address_base + 0x7a57d4))
        return guard_refused(__LINE__);
    static const DWORD entries[27] = {
        0x2f10f4, 0x2eea7a, 0x2f0730, 0x2f10a4, 0x1f5891, 0x2d96a2, 0x2eea74, 0x2eea80, 0x1f58a5,
        0x2da614, 0x2dd174, 0x1f58b9, 0x1f58cd, 0x2f10fa, 0x2da506, 0x2eff50, 0x2f0408, 0x2d970f,
        0x2d979e, 0x2d97f8, 0x2d97fe, 0x2d9e24, 0x2d9e84, 0x2d9dc4, 0x2f08e3, 0x2eea86, 0x2ef1e0};
    if (!readable(base + 0x7a5a7c, sizeof(entries)))
        return guard_refused(__LINE__);
    void **table = (void **)(base + 0x7a5a7c);
    for (int i = 0; i < 27; i++)
        if ((uintptr_t)table[i] != address_base + entries[i])
            return guard_refused(__LINE__);
    const DWORD slots[5] = {3, 15, 16, 24, 26},
                targets[5] = {0x7a5afc, 0x7a5aec, 0x7a5af0, 0x7a5af8, 0x7a5ae8};
    for (int i = 0; i < 5; i++) {
        BYTE *thunk = base + entries[slots[i]];
        if (!readable(thunk, 6) || thunk[0] != 0xff || thunk[1] != 0x25 ||
            *(DWORD *)(thunk + 2) != (DWORD)(address_base + targets[i]))
            return guard_refused(__LINE__);
    }
    /* Original native entry bytes for newly used Settings UI routines. */
    static const BYTE entry_0[] = {0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68,
                                   0xfc, 0xfb, 0x8f, 0x00, 0x64, 0xa1};
    if (!relocated_entry_matches(base, address_base, 0x50af0, entry_0, sizeof(entry_0), 6))
        return guard_refused(__LINE__);
    static const BYTE entry_1[] = {0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68,
                                   0x08, 0xf4, 0x8f, 0x00, 0x64, 0xa1};
    if (!relocated_entry_matches(base, address_base, 0x43800, entry_1, sizeof(entry_1), 6))
        return guard_refused(__LINE__);
    static const BYTE entry_2[] = {0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68,
                                   0x18, 0x19, 0x90, 0x00, 0x64, 0xa1};
    if (!relocated_entry_matches(base, address_base, 0x8e8d0, entry_2, sizeof(entry_2), 6))
        return guard_refused(__LINE__);
    static const BYTE entry_3[] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x6a,
                                   0xff, 0x68, 0x46, 0xf7, 0x8f, 0x00};
    if (!relocated_entry_matches(base, address_base, 0x4b530, entry_3, sizeof(entry_3), 9))
        return guard_refused(__LINE__);
    static const BYTE entry_4[] = {0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68,
                                   0x08, 0xf4, 0x8f, 0x00, 0x64, 0xa1};
    if (!relocated_entry_matches(base, address_base, 0x8f580, entry_4, sizeof(entry_4), 6))
        return guard_refused(__LINE__);
    static const BYTE remove_start[] = {0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68,
                                        0x38, 0xf4, 0x8f, 0x00, 0x64, 0xa1};
    if (!relocated_entry_matches(base, address_base, 0x8e9d0, remove_start, sizeof(remove_start),
                                 6))
        return guard_refused(__LINE__);
    static const BYTE toggle_0[] = {0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68,
                                    0x74, 0xdf, 0x8f, 0x00, 0x64, 0xa1};
    if (!relocated_entry_matches(base, address_base, 0x22030, toggle_0, sizeof(toggle_0), 6))
        return guard_refused(__LINE__);
    static const BYTE toggle_1[] = {0x55, 0x8b, 0xec, 0xa1, 0xa4, 0xba,
                                    0xbf, 0x00, 0x8b, 0x55, 0x08, 0x56};
    if (!relocated_entry_matches(base, address_base, 0x48830, toggle_1, sizeof(toggle_1), 4))
        return guard_refused(__LINE__);
    static const BYTE toggle_2[] = {0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68,
                                    0xa8, 0xf5, 0x8f, 0x00, 0x64, 0xa1};
    if (!relocated_entry_matches(base, address_base, 0x482b0, toggle_2, sizeof(toggle_2), 6))
        return guard_refused(__LINE__);
    static const BYTE toggle_3[] = {0x55, 0x8b, 0xec, 0x8b, 0x55, 0x08,
                                    0x8b, 0x02, 0x89, 0x41, 0x20, 0x8b};
    if (!readable(base + 0x48280, sizeof(toggle_3)) ||
        memcmp(base + 0x48280, toggle_3, sizeof(toggle_3)))
        return guard_refused(__LINE__);
    static const BYTE raw_start[] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x83, 0xec, 0x08};
    static const BYTE key_start[] = {0x55, 0x8b, 0xec, 0x53, 0x56, 0x8b, 0x75, 0x08};
    static const BYTE enable_start[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x08, 0x53, 0x8a, 0x5d, 0x08};
    return readable(base + 0x50930, sizeof(raw_start)) &&
           readable(base + 0x508a0, sizeof(key_start)) &&
           readable(base + 0x4b4a0, sizeof(enable_start)) &&
           !memcmp(base + 0x50930, raw_start, sizeof(raw_start)) &&
           !memcmp(base + 0x508a0, key_start, sizeof(key_start)) &&
           !memcmp(base + 0x4b4a0, enable_start, sizeof(enable_start));
}

static BOOL validate_image(BYTE *base) {
    return validate_image_at(base, (uintptr_t)base);
}

#include "audio_decode_dispatch.h"
#include "mod_localization.h"
#include "mods_vfs.h"
static BOOL latin_pack_enabled(void) {
    WCHAR value[16];
    GetPrivateProfileStringW(L"languages", L"latin_enabled", L"0", value, 16, config_path);
    return !wcscmp(value, L"1") || !_wcsicmp(value, L"true");
}
static BOOL cjk_pack_enabled(void) {
    WCHAR value[16];
    GetPrivateProfileStringW(L"languages", L"cjk_enabled", L"", value, 16, config_path);
    if (*value)
        return !_wcsicmp(value, L"true") || !wcscmp(value, L"1");
    return GetPrivateProfileIntW(L"diagnostics", L"cjk_render_probe", 0, config_path) != 0;
}
static BOOL cjk_component_enabled(void) {
    return cjk_pack_enabled() || latin_pack_enabled();
}
#include "lastfm_utf8.h"
#include "friend_utf8.h"
#include "progression_probe.h"
#include "car_capacity_trace.h"
#include "recent_tracks.h"
#include "recent_track_stars.h"
#include "first_prestige_entry.h"
#include "progression_domain.h"
#include "prestige_prompt.h"
#include "progression_view.h"
#include "progression_economy.h"
#include "progression_rank.h"
#include "progression_ghost.h"
#include "race_camera.h"
#include "race_culling.h"
#include "lastfm_scrobbler.h"
#include "progression_rewards.h"
#include "customs_unlocks.h"
#include "progression_level_reward.h"
#include "cjk_fonts.h"
#include "cjk_direct_visuals.h"
#include "unicode_trace.h"
#include "vsync.h"
#include "string_alias.h"
/* Steam can retain the original WNDPROC and deliver overlay text directly,
 * bypassing a later SetWindowLongPtr subclass. Keep both routes equivalent. */
static WNDPROC text_entry_native_previous;
static unsigned text_entry_native_messages;
static LRESULT CALLBACK text_entry_native_proc(HWND window, UINT message, WPARAM key,
                                               LPARAM flags) {
    if (picker_search_message(window, message, key, flags) ||
        text_entry_message(window, message, key, flags)) {
        if (text_entry_native_messages++ < 8)
            log_line("Text input accepted through original window procedure.");
        return message == WM_UNICHAR && key == UNICODE_NOCHAR ? TRUE : 0;
    }
    return text_entry_native_previous(window, message, key, flags);
}
static BOOL install_text_entry_native(BYTE *base) {
    static const BYTE expected[] = {0x55, 0x8b, 0xec, 0x53, 0x8b, 0x5d, 0x0c};
    return unicode_detour(base + 0x8c6e0, expected, sizeof(expected), text_entry_native_proc,
                          (void **)&text_entry_native_previous);
}

__declspec(dllexport) BOOL __cdecl ReRiffConfigureNativeReel(void **methods, int count) {
    WCHAR path[MAX_PATH];
    DWORD length = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (!length || length >= MAX_PATH || !supported_file(path) || count != 7 ||
        !readable(methods, 7 * sizeof(void *)))
        return FALSE;
    for (int i = 0; i < 7; i++)
        if (!methods[i])
            return FALSE;
    reel_ctor = (ReelCtorFn)methods[0];
    reel_add = (ReelAddFn)methods[1];
    reel_limit = (ReelLimitFn)methods[2];
    reel_tick = (ReelTickFn)methods[3];
    reel_move = (ReelMoveFn)methods[4];
    reel_selection = (ReelSelectionFn)methods[5];
    reel_bar = (ReelBarFn)methods[6];
    bridge_ready = TRUE;
    return TRUE;
}

__declspec(dllexport) BOOL __cdecl ReRiffConfigureNativeGraphics(void **methods, int count) {
    WCHAR path[MAX_PATH];
    DWORD length = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (!length || length >= MAX_PATH || !supported_file(path) || count != 2 ||
        !readable(methods, 2 * sizeof(void *)) || !methods[0] || !methods[1])
        return FALSE;
    graphics_resize = (GraphicsBridgeFn)methods[0];
    graphics_rescale = (GraphicsBridgeFn)methods[1];
    graphics_bridge_ready = TRUE;
    return TRUE;
}
__declspec(dllexport) BOOL __cdecl ReRiffConfigureNativePrompt(void **methods, int count) {
    WCHAR path[MAX_PATH];
    DWORD length = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (!length || length >= MAX_PATH || !supported_file(path) || count != 2 ||
        !readable(methods, 8) || !methods[0] || !methods[1])
        return FALSE;
    overlay_push = (SaveOverlayFn)methods[0];
    overlay_pop = (SaveOverlayFn)methods[1];
    return TRUE;
}
__declspec(dllexport) BOOL __cdecl ReRiffConfigureNativeUiScale(void **methods, int count) {
    WCHAR path[MAX_PATH];
    DWORD length = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (!length || length >= MAX_PATH || !supported_file(path) || count != 1 ||
        !readable(methods, 4) || !methods[0])
        return FALSE;
    ui_font_setup = (GraphicsBridgeFn)methods[0];
    return TRUE;
}

__declspec(dllexport) BOOL __cdecl ReRiffStartEngineMenu(void) {
    if (InterlockedCompareExchange(&installed, 1, 0))
        return installed == 2;
    WCHAR path[MAX_PATH];
    DWORD length = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return FALSE;
    WCHAR *slash = wcsrchr(path, L'\\');
    if (!slash || (size_t)(slash - path) + 1 + wcslen(L"logs\\ReRiff-game.log") >= MAX_PATH)
        return FALSE;
    wcscpy(config_path, path);
    config_path[slash - path + 1] = 0;
    wcscpy(log_path, config_path);
    wcscat(log_path, L"logs");
    wcscpy(log_path, config_path);
    wcscat(log_path, L"logs\\ReRiff-game.log");
    wcscat(config_path, L"server.ini");
    if (rr_log_ini(config_path, L"engine_menu")) {
        WCHAR logs[MAX_PATH];
        wcscpy(logs, log_path);
        WCHAR *end = wcsrchr(logs, L'\\');
        if (end) {
            *end = 0;
            CreateDirectoryW(logs, NULL);
        }
    }
    if (!fatal_handler_installed) {
        AddVectoredExceptionHandler(1, reriff_fatal_exception);
        fatal_handler_installed = TRUE;
    }
    BYTE *base = (BYTE *)GetModuleHandleW(NULL);
    if (!supported_file(path)) {
        log_line("Refused: unsupported Game.exe file hash or size.");
        return FALSE;
    }
    if (!validate_image(base)) {
        char detail[128];
        snprintf(detail, sizeof(detail), "Refused: runtime menu bytes differ; image base=%p.",
                 (void *)base);
        log_line(detail);
        return FALSE;
    }
    if (!bridge_ready) {
        log_line("Native file-picker bridge unavailable; update ReRiff.ClientConfig.dll with this "
                 "menu DLL.");
        return FALSE;
    }
    HMODULE pinned;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            (const WCHAR *)(uintptr_t)&ReRiffStartEngineMenu, &pinned))
        return FALSE;
    if (!install_mods_vfs(base, path))
        log_line("Mods VFS hook refused: native archive loader differs.");
    if (!install_recent_tracks(base))
        log_line("Recent Tracks extension refused: original CIL differs.");
    if (!install_race_camera(base))
        log_line("Race free-look camera hook refused: client configuration or frame setup failed.");
    if (!install_race_culling(base))
        log_line("Track culling disable refused: unsupported image or manager fields.");
    postfx_install(base);
    if (!install_scrobbler(base))
        log_line("Race tick hook refused: original race vtable differs.");
    if (!install_friend_utf8(base))
        log_line("Friend UTF-8 correction refused: original CIL bytes differ.");
    if (!install_lastfm_utf8(base))
        log_line("Last.fm UTF-8 correction refused: original CIL bytes differ.");
    if (!install_progression_economy(base))
        log_line("Economy trace wrappers refused: original CIL differs.");
    if (!install_progression_rank(base))
        log_line("Permanent Rank hook refused: original checker differs.");
    start_progression_probe(base);
    start_car_trace(base);
    if (!install_audio_decode_dispatch(base))
        log_line("Audio decode dispatch guard refused; original decoder retained.");
    void **table = (void **)(base + 0x7a5a7c);
    DWORD protection;
    if (!VirtualProtect(table, 27 * sizeof(void *), PAGE_READWRITE, &protection))
        return FALSE;
    original_init = (ScreenFn)table[15];
    original_cleanup = (ScreenFn)table[16];
    original_input = (InputFn)table[24];
    original_colour = (ColourFn)table[26];
    original_tick = (TickFn)table[3];
    enable_input = (EnableFn)(base + 0x4b4a0);
    base_tick = (TickFn)(base + 0x2e28f0);
    raw_text = (RawTextFn)(base + 0x50930);
    key_text = (KeyTextFn)(base + 0x508a0);
    create_text = (CreateTextFn)(base + 0x50af0);
    game_allocate = *(void *(__cdecl **)(size_t))(base + 0x52d4b4);
    reel_vtable = (void **)(base + 0x7a5740);
    input_manager = (void **)(base + 0x80d410);
    create_sprite = (SpriteFn)(base + 0x22030);
    ui_instance = (void **)(base + 0x7fbaa4);
    create_blank_button = (BlankButtonFn)(base + 0x222f0);
    server_button_sprite = (ServerButtonSpriteFn)(base + 0x222c0);
    sprite_def = (SpriteDefFn)(base + 0x48830);
    sprite_origin = (SpriteDefFn)(base + 0x482b0);
    sprite_position = (PositionFn)(base + 0x48280);
    add_item = (AddFn)(base + 0x43800);
    add_screen = (AddFn)(base + 0x8e8d0);
    remove_screen = (AddFn)(base + 0x8e9d0);
    menu_item = (EnableFn)(base + 0x4b530);
    set_focus = (FocusFn)(base + 0x8f580);
    InterlockedExchangePointer(&table[3], (void *)&hook_tick);
    InterlockedExchangePointer(&table[15], (void *)&hook_init);
    InterlockedExchangePointer(&table[16], (void *)&hook_cleanup);
    InterlockedExchangePointer(&table[24], (void *)&hook_input);
    InterlockedExchangePointer(&table[26], (void *)&hook_colour);
    DWORD ignored;
    VirtualProtect(table, 27 * sizeof(void *), protection, &ignored);
    if (!install_display_modes(base))
        log_line("Native display-mode extension could not be installed.");
    if (!install_vsync(base))
        log_line("Native VSync control could not be installed.");
    if (!install_recent_stars(base))
        log_line("Recent Tracks stars refused: native row layout differs.");
    if (!install_graphics_aa_menu(base))
        log_line("Native antialiasing control could not be installed.");
    if (!install_main_branding(base))
        log_line("Main-menu branding could not be installed.");
    if (!install_save_prompt(base))
        log_line("Native save prompt could not be installed.");
    if (!install_progression_ghost(base))
        log_line("Singleplayer ghost achievement hook refused: original versus entry differs.");
    if (!install_customs_unlocks(base))
        log_line("Customs unlock extension refused: original summary block differs.");
    if (!install_progression_rewards(base))
        log_line("Native reward entry hooks refused; original awards retained.");
    if (!install_progression_level_quote(base))
        log_line("Level-up reward message quote refused; original message retained.");
    if (!install_progression_view(base))
        log_line("Permanent-level Profile display hook unavailable.");
    if (!install_text_entry_native(base))
        log_line("Original text-input entry hook refused: prologue differs.");
    if (!install_ui_scale(base))
        log_line("Native UI-scale extension could not be installed.");
    install_unicode_trace(base);
    if (!install_string_alias(base))
        log_line("Custom car name aliases unavailable: string manager entry differs.");
    if (borderless_active || (vsync_installed && !InterlockedCompareExchange(&vsync_enabled, 0, 0)))
        aa_attach();
    InterlockedExchange(&installed, 2);
    log_line("Engine menu hooks installed.");
    return TRUE;
}

/* Menu startup and the optional existing server toast have separate jobs. */
__declspec(dllexport) void __cdecl ReRiffShowServerToastW(const WCHAR *endpoint) {
    ReRiffStartEngineMenu();
    NativeServerToastW(endpoint);
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    return NotificationDllMain(instance, reason, reserved);
}
