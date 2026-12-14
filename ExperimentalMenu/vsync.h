/* Native VSync override and unlocked frame-time pacing for Game.exe. */
#include "game_layouts.h"

static volatile float vsync_slot_ms[2];
static volatile float vsync_last_ms;
static DWORD vsync_cached_frame = (DWORD)-1;
static float vsync_cached_period;

typedef float(__thiscall *FramePeriodFn)(void *);
typedef BYTE(__thiscall *Case2ResetFn)(void *, void *);
typedef int(__thiscall *UiScreenTickFn)(void *, float, DWORD, DWORD);
static FramePeriodFn vsync_period_original;
static Case2ResetFn vsync_case2_original;
static UiScreenTickFn vsync_ui_tick_original;
static void *vsync_pace_original __attribute__((used));
static void *vsync_pace_resume __attribute__((used));

#define VSYNC_UI_SLOTS 16
typedef struct {
    void *screen;
    float accum;
    DWORD stamp;
} VsyncUiRepeatSlot;
static VsyncUiRepeatSlot vsync_ui_slots[VSYNC_UI_SLOTS];
static DWORD vsync_ui_stamp;

static DWORD vsync_desired_interval(void) {
    return InterlockedCompareExchange(&vsync_enabled, 0, 0) ? D3DPRESENT_INTERVAL_DEFAULT
                                                            : D3DPRESENT_INTERVAL_IMMEDIATE;
}

static BOOL vsync_current_interval(DWORD *out) {
    if (!out)
        return FALSE;
    BYTE *base = (BYTE *)GetModuleHandleW(NULL);
    RrGraphicsBackend **singleton = (RrGraphicsBackend **)(base + RR_RVA_GRAPHICS_BACKEND_PTR);
    if (!readable(singleton, sizeof(*singleton)) ||
        !readable(*singleton, offsetof(RrGraphicsBackend, presentation_interval) +
                                  sizeof((*singleton)->presentation_interval)))
        return FALSE;
    *out = (*singleton)->presentation_interval;
    return TRUE;
}

static BOOL vsync_needs_reset(void) {
    DWORD current = 0;
    if (!vsync_installed || !vsync_current_interval(&current))
        return FALSE;
    return current != vsync_desired_interval();
}

static void vsync_reset_timing(void) {
    vsync_slot_ms[0] = 0.0f;
    vsync_slot_ms[1] = 0.0f;
    vsync_last_ms = 0.0f;
    vsync_cached_frame = (DWORD)-1;
    ZeroMemory(vsync_ui_slots, sizeof(vsync_ui_slots));
    vsync_ui_stamp = 0;
}

static volatile LONG vsync_timer_period_state; /* 0=uninit, 1=enabled, -1=unavailable */

static BOOL vsync_ensure_timer_period(void) {
    LONG state = InterlockedCompareExchange(&vsync_timer_period_state, 0, 0);
    if (state != 0)
        return state > 0;
    HMODULE winmm = GetModuleHandleW(L"winmm.dll");
    if (!winmm)
        winmm = LoadLibraryW(L"winmm.dll");
    typedef UINT(WINAPI * TimeBeginPeriodFn)(UINT);
    union {
        FARPROC proc;
        TimeBeginPeriodFn fn;
    } u;
    u.proc = winmm ? GetProcAddress(winmm, "timeBeginPeriod") : NULL;
    if (u.fn && u.fn(1) == 0) {
        InterlockedCompareExchange(&vsync_timer_period_state, 1, 0);
        return TRUE;
    }
    InterlockedCompareExchange(&vsync_timer_period_state, -1, 0);
    return FALSE;
}

static int vsync_get_framerate_limit(void) {
    if (InterlockedCompareExchange(&vsync_enabled, 0, 0) != 0)
        return RR_FPS_VSYNC;
    return (int)InterlockedCompareExchange(&vsync_fps_cap, 0, 0);
}

static void vsync_set_framerate_limit(int limit) {
    if (limit < 0) {
        InterlockedExchange(&vsync_fps_cap, 0);
        InterlockedExchange(&vsync_enabled, 1);
    } else {
        if (limit > 0) {
            if (limit < RR_FPS_MIN)
                limit = RR_FPS_MIN;
            else if (limit > RR_FPS_MAX)
                limit = RR_FPS_MAX;
            vsync_ensure_timer_period();
        }
        InterlockedExchange(&vsync_fps_cap, limit);
        InterlockedExchange(&vsync_enabled, 0);
    }
    vsync_reset_timing();
}

__attribute__((used, force_align_arg_pointer)) static float __cdecl
vsync_pace_unlocked(void *backend_ptr) {
    RrGraphicsBackend *backend = (RrGraphicsBackend *)backend_ptr;
    LARGE_INTEGER now, freq;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    DWORD prev_qpc = backend->last_frame_qpc_lo;
    LONG cap = InterlockedCompareExchange(&vsync_fps_cap, 0, 0);
    double min_ms = cap > 0 ? (1000.0 / (double)cap) : 0.25;
    BOOL can_sleep = cap > 0 && InterlockedCompareExchange(&vsync_timer_period_state, 0, 0) > 0;
    double elapsed_ms = 1.0;
    if (freq.QuadPart > 0) {
        DWORD delta = now.LowPart - prev_qpc;
        elapsed_ms = ((double)delta * 1000.0) / (double)freq.QuadPart;
        while (elapsed_ms < min_ms) {
            if (can_sleep && (min_ms - elapsed_ms) > 2.0)
                Sleep(1);
            else
                YieldProcessor();
            QueryPerformanceCounter(&now);
            delta = now.LowPart - prev_qpc;
            elapsed_ms = ((double)delta * 1000.0) / (double)freq.QuadPart;
        }
    }
    float frame_ms = (float)elapsed_ms;
    if (!(frame_ms > 0.0f))
        frame_ms = 1.0f;
    float sim_ms = frame_ms > 100.0f ? 100.0f : frame_ms;
    DWORD slot = backend->active_buffer_index;
    DWORD prev_vblanks = backend->frame_ticks;
    float refresh_ms = backend->frame_interval_ms;
    if (refresh_ms > 0.0f && prev_vblanks <= 30)
        backend->elapsed_time += (sim_ms - (float)prev_vblanks * refresh_ms) * 0.001f;
    backend->frame_steps[slot & 1U] = 1;
    backend->last_frame_steps = 1;
    backend->last_frame_qpc_lo = now.LowPart;
    backend->last_frame_ms = frame_ms;
    vsync_slot_ms[slot & 1U] = sim_ms;
    vsync_last_ms = sim_ms;
    return frame_ms;
}

__attribute__((naked, noinline)) static void vsync_pace_entry(void) {
    __asm__("cmpl $0, _vsync_enabled\n"
            "jne 1f\n"
            "push %esi\n"
            "call _vsync_pace_unlocked\n"
            "fstps (%esp)\n"
            "movss (%esp), %xmm1\n"
            "add $4, %esp\n"
            "jmp *_vsync_pace_resume\n"
            "1:\n"
            "jmp *_vsync_pace_original\n");
}

static VsyncUiRepeatSlot *vsync_ui_slot(void *screen) {
    VsyncUiRepeatSlot *free_slot = NULL;
    VsyncUiRepeatSlot *oldest = &vsync_ui_slots[0];
    DWORD oldest_age = 0;
    for (int i = 0; i < VSYNC_UI_SLOTS; i++) {
        if (vsync_ui_slots[i].screen == screen) {
            vsync_ui_slots[i].stamp = ++vsync_ui_stamp;
            return &vsync_ui_slots[i];
        }
        if (!vsync_ui_slots[i].screen && !free_slot) {
            free_slot = &vsync_ui_slots[i];
        } else if (vsync_ui_slots[i].screen) {
            DWORD age = vsync_ui_stamp - vsync_ui_slots[i].stamp;
            if (age >= oldest_age) {
                oldest_age = age;
                oldest = &vsync_ui_slots[i];
            }
        }
    }
    VsyncUiRepeatSlot *slot = free_slot ? free_slot : oldest;
    slot->screen = screen;
    slot->accum = 0.0f;
    slot->stamp = ++vsync_ui_stamp;
    return slot;
}

static int __thiscall vsync_ui_screen_tick(void *screen_ptr, float dt, DWORD skip_input,
                                           DWORD arg3) {
    RrUiScreen *screen = (RrUiScreen *)screen_ptr;
    if (InterlockedCompareExchange(&vsync_enabled, 0, 0) != 0 || !screen ||
        (skip_input & 0xffU) != 0)
        return vsync_ui_tick_original(screen_ptr, dt, skip_input, arg3);

    int dir_before = screen->repeat_dir;
    int item_before = screen->repeat_item_id;
    int count_before = screen->repeat_countdown;
    int bump = (dir_before != 0 ? 1 : 0) + (item_before != -1 ? 1 : 0);
    VsyncUiRepeatSlot *slot = vsync_ui_slot(screen_ptr);
    if (bump == 0 || count_before <= 0) {
        slot->accum = 0.0f;
        return vsync_ui_tick_original(screen_ptr, dt, skip_input, arg3);
    }

    float clamped_dt = dt;
    if (!(clamped_dt > 0.0f))
        clamped_dt = 0.0f;
    else if (clamped_dt > 0.1f)
        clamped_dt = 0.1f;

    slot->accum += clamped_dt * 60.0f;
    int steps = (int)slot->accum;
    if (steps <= 0) {
        screen->repeat_countdown = count_before + bump;
        int result = vsync_ui_tick_original(screen_ptr, dt, skip_input, arg3);
        int dir_after = screen->repeat_dir;
        int item_after = screen->repeat_item_id;
        int count_after = screen->repeat_countdown;
        if (dir_after == dir_before && item_after == item_before) {
            screen->repeat_countdown = count_before;
        } else {
            slot->accum = 0.0f;
            if (count_after == count_before + bump)
                screen->repeat_countdown = count_before;
        }
        return result;
    }

    slot->accum -= (float)steps;
    if (slot->accum < 0.0f)
        slot->accum = 0.0f;
    if (steps > 1 && count_before > 1) {
        int extra = steps - 1;
        if (extra >= count_before)
            extra = count_before - 1;
        screen->repeat_countdown = count_before - extra;
    }
    int result = vsync_ui_tick_original(screen_ptr, dt, skip_input, arg3);
    if (screen->repeat_dir != dir_before || screen->repeat_item_id != item_before)
        slot->accum = 0.0f;
    return result;
}

static float __thiscall vsync_frame_period(void *device_ptr) {
    RrGraphicsDevice *device = (RrGraphicsDevice *)device_ptr;
    if (InterlockedCompareExchange(&vsync_enabled, 0, 0) != 0) {
        vsync_cached_frame = (DWORD)-1;
        float orig = vsync_period_original(device_ptr);
        if (orig > 0.0f)
            device->fps = 1.0f / orig;
        return orig;
    }
    DWORD frame = device->frame_number;
    if (frame != vsync_cached_frame) {
        DWORD finished_slot = device->active_slot ^ 1U;
        float ms = vsync_slot_ms[finished_slot & 1U];
        if (!(ms > 0.0f))
            ms = vsync_last_ms;
        if (ms > 0.0f) {
            if (ms < 0.25f)
                ms = 0.25f;
            else if (ms > 100.0f)
                ms = 100.0f;
            vsync_cached_period = ms * 0.001f;
        } else {
            vsync_cached_period = vsync_period_original(device_ptr);
        }
        if (vsync_cached_period > 0.0f)
            device->fps = 1.0f / vsync_cached_period;
        vsync_cached_frame = frame;
    }
    return vsync_cached_period;
}

static BYTE __thiscall vsync_case2_hook(void *backend_ptr, void *request_ptr) {
    RrGraphicsBackend *backend = (RrGraphicsBackend *)backend_ptr;
    const RrResetRequest *request = (const RrResetRequest *)request_ptr;
    DWORD desired = vsync_desired_interval();
    if (backend->presentation_interval != desired) {
        DWORD saved_samples = backend->multisample_count;
        DWORD req_samples = request->multisample_count;
        backend->multisample_count = req_samples ^ 1U;
        BYTE ok = vsync_case2_original(backend_ptr, request_ptr);
        if (!ok)
            backend->multisample_count = saved_samples;
        return ok;
    }
    return vsync_case2_original(backend_ptr, request_ptr);
}

static BOOL vsync_apply_reset(void) {
    if (!vsync_installed || !display_installed || !graphics_bridge_ready)
        return FALSE;
    void *pc = display_pc();
    if (!pc)
        return FALSE;
    if (display_pc == native_display_pc && !aa_device && !aa_attach()) {
        log_line("VSync apply refused: original graphics device could not be attached.");
        return FALSE;
    }
    DisplayMode current;
    BYTE full, sync;
    mode_current_original(pc, &current, &full, &sync);
    if (!current.render_width)
        current.render_width = current.width;
    if (!current.render_height)
        current.render_height = current.height;
    BYTE desired_full = borderless_active ? FALSE : full;
    if (extended_mode_set(pc, &current, TRUE, desired_full)) {
        graphics_notify_resize();
        log_line("VSync reset applied.");
        return TRUE;
    }
    log_line("VSync reset failed; previous presentation interval retained.");
    return FALSE;
}

static BOOL validate_vsync(BYTE *base, uintptr_t address) {
    static const BYTE period_fld[] = {0xd9, 0x80, 0xb4, 0x04, 0x00, 0x00};
    static const BYTE case2_bytes[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x70};
    static const BYTE sample_cmp[] = {0x3b, 0x87, 0x50, 0x02, 0x00, 0x00, 0x75, 0x0e};
    static const BYTE pace_bytes[] = {0x8d, 0x84, 0x24, 0x98, 0x00, 0x00, 0x00};
    static const BYTE resume_bytes[] = {0xf3, 0x0f, 0x58, 0x8e, 0x84, 0x0b, 0x00, 0x00};
    static const BYTE device_fps_bytes[] = {0xf3, 0x0f, 0x10, 0x80, 0xb4, 0x04, 0x00, 0x00, 0xf3,
                                            0x0f, 0x5e, 0xc8, 0xf3, 0x0f, 0x11, 0x4f, 0x2c};
    static const BYTE anim_fps_bytes[] = {0x8b, 0x46, 0x24, 0x0f, 0x28, 0xca,
                                          0xf3, 0x0f, 0x5e, 0x4e, 0x2c};
    static const BYTE ui_tick_bytes[] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf0};
    static const BYTE ui_dir_repeat[] = {0xff, 0x4f, 0x30, 0x0f, 0x85, 0xaa, 0x02, 0x00, 0x00};
    static const BYTE ui_item_repeat[] = {0xff, 0x4f, 0x30, 0x75, 0x73};
    return readable(base + RR_RVA_VSYNC_PERIOD_VSLOT, 4) &&
           *(DWORD *)(base + RR_RVA_VSYNC_PERIOD_VSLOT) == (DWORD)(address + RR_RVA_VSYNC_PERIOD_FN) &&
           readable(base + RR_RVA_VSYNC_PERIOD_FN, 11) && base[RR_RVA_VSYNC_PERIOD_FN] == 0xa1 &&
           *(DWORD *)(base + RR_RVA_VSYNC_PERIOD_FN + 1) ==
               (DWORD)(address + RR_RVA_GRAPHICS_BACKEND_PTR) &&
           !memcmp(base + RR_RVA_VSYNC_PERIOD_FN + 5, period_fld, sizeof(period_fld)) &&
           readable(base + RR_RVA_VSYNC_CASE2_FN, sizeof(case2_bytes)) &&
           !memcmp(base + RR_RVA_VSYNC_CASE2_FN, case2_bytes, sizeof(case2_bytes)) &&
           readable(base + RR_RVA_VSYNC_CASE2_SAMPLE_CMP, sizeof(sample_cmp)) &&
           !memcmp(base + RR_RVA_VSYNC_CASE2_SAMPLE_CMP, sample_cmp, sizeof(sample_cmp)) &&
           readable(base + RR_RVA_VSYNC_PACE_SITE, sizeof(pace_bytes)) &&
           !memcmp(base + RR_RVA_VSYNC_PACE_SITE, pace_bytes, sizeof(pace_bytes)) &&
           readable(base + RR_RVA_VSYNC_PACE_RESUME, sizeof(resume_bytes)) &&
           !memcmp(base + RR_RVA_VSYNC_PACE_RESUME, resume_bytes, sizeof(resume_bytes)) &&
           readable(base + RR_RVA_VSYNC_DEVICE_FPS_SITE, sizeof(device_fps_bytes)) &&
           !memcmp(base + RR_RVA_VSYNC_DEVICE_FPS_SITE, device_fps_bytes, sizeof(device_fps_bytes)) &&
           readable(base + RR_RVA_VSYNC_ANIM_FPS_SITE, sizeof(anim_fps_bytes)) &&
           !memcmp(base + RR_RVA_VSYNC_ANIM_FPS_SITE, anim_fps_bytes, sizeof(anim_fps_bytes)) &&
           readable(base + RR_RVA_UI_SCREEN_TICK_FN, sizeof(ui_tick_bytes)) &&
           !memcmp(base + RR_RVA_UI_SCREEN_TICK_FN, ui_tick_bytes, sizeof(ui_tick_bytes)) &&
           readable(base + RR_RVA_UI_DIR_REPEAT_SITE, sizeof(ui_dir_repeat)) &&
           !memcmp(base + RR_RVA_UI_DIR_REPEAT_SITE, ui_dir_repeat, sizeof(ui_dir_repeat)) &&
           readable(base + RR_RVA_UI_ITEM_REPEAT_SITE, sizeof(ui_item_repeat)) &&
           !memcmp(base + RR_RVA_UI_ITEM_REPEAT_SITE, ui_item_repeat, sizeof(ui_item_repeat));
}

static BOOL install_vsync(BYTE *base) {
    if (!validate_vsync(base, (uintptr_t)base))
        return FALSE;
    static const BYTE case2_bytes[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x70};
    static const BYTE pace_bytes[] = {0x8d, 0x84, 0x24, 0x98, 0x00, 0x00, 0x00};
    static const BYTE ui_tick_bytes[] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf0};
    int limit = rr_framerate_limit(config_path);
    vsync_set_framerate_limit(limit);
    if (!unicode_detour(base + RR_RVA_VSYNC_CASE2_FN, case2_bytes, sizeof(case2_bytes),
                        (void *)vsync_case2_hook, (void **)&vsync_case2_original))
        return FALSE;
    vsync_pace_resume = base + RR_RVA_VSYNC_PACE_RESUME;
    if (!unicode_detour(base + RR_RVA_VSYNC_PACE_SITE, pace_bytes, sizeof(pace_bytes),
                        (void *)vsync_pace_entry, &vsync_pace_original))
        return FALSE;
    if (!unicode_detour(base + RR_RVA_UI_SCREEN_TICK_FN, ui_tick_bytes, sizeof(ui_tick_bytes),
                        (void *)vsync_ui_screen_tick, (void **)&vsync_ui_tick_original))
        return FALSE;
    void **period_slot = (void **)(base + RR_RVA_VSYNC_PERIOD_VSLOT);
    DWORD old, ignored;
    if (!VirtualProtect(period_slot, sizeof(void *), PAGE_READWRITE, &old))
        return FALSE;
    vsync_period_original = (FramePeriodFn)*period_slot;
    InterlockedExchangePointer(period_slot, (void *)vsync_frame_period);
    VirtualProtect(period_slot, sizeof(void *), old, &ignored);
    InterlockedExchange(&vsync_override, 1);
    vsync_installed = TRUE;
    char trace[96];
    if (limit < 0)
        snprintf(trace, sizeof(trace), "Native framerate control installed (vsync).");
    else if (limit == 0)
        snprintf(trace, sizeof(trace), "Native framerate control installed (unlocked).");
    else
        snprintf(trace, sizeof(trace), "Native framerate control installed (%d fps).", limit);
    log_line(trace);
    return TRUE;
}
