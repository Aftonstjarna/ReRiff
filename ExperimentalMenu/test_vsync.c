#include "engine_menu.c"
#include <math.h>
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c);                                        \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static int original_period_calls;
static float original_period_value = 1.0f / 60.0f;
static float __thiscall mock_period_original(void *device) {
    (void)device;
    original_period_calls++;
    return original_period_value;
}

static int case2_calls;
static DWORD case2_seen_samples, case2_saved_samples_during_call;
static BYTE case2_return_value = TRUE;
static BYTE __thiscall mock_case2_original(void *backend, void *request) {
    case2_calls++;
    case2_saved_samples_during_call = *(DWORD *)((BYTE *)backend + 0x250);
    case2_seen_samples = *(DWORD *)((BYTE *)request + 0x18);
    if (case2_return_value) {
        *(DWORD *)((BYTE *)backend + 0x250) = case2_seen_samples;
        *(DWORD *)((BYTE *)backend + 0x1ec) = vsync_desired_interval();
    }
    return case2_return_value;
}

typedef struct {
    BYTE raw[0x48];
} FakeUiScreen;

static DWORD mock_ui_held_dir;
static int mock_ui_held_item = -1;
static DWORD mock_ui_item_flags;
static int mock_ui_dir_fires, mock_ui_item_fires;
static int __thiscall mock_ui_tick_original(void *screen, float dt, DWORD skip_input, DWORD arg3) {
    (void)dt;
    (void)arg3;
    if (skip_input & 0xffU)
        return -1;

    int *dir = (int *)((BYTE *)screen + 0x2c);
    int *countdown = (int *)((BYTE *)screen + 0x30);
    int *prev_item = (int *)((BYTE *)screen + 0x34);
    int *cur_item = (int *)((BYTE *)screen + 0x3c);

    if (mock_ui_held_dir == 0) {
        if (*dir != 0) {
            *dir = 0;
            *countdown = 1;
        }
    } else if (*dir == 0) {
        *dir = (int)mock_ui_held_dir;
        *countdown = 20;
        mock_ui_dir_fires++;
    } else {
        (*countdown)--;
        if (*countdown == 0) {
            mock_ui_dir_fires++;
            *countdown = 10;
        }
    }

    *cur_item = mock_ui_held_item;
    if (*cur_item == -1) {
        *prev_item = -1;
    } else if (*prev_item == *cur_item) {
        (*countdown)--;
        if (*countdown == 0) {
            if (mock_ui_item_flags & 0x10U) {
                *countdown = 1;
            } else if (mock_ui_item_flags & 0x20U) {
                mock_ui_item_fires++;
                *countdown = 4;
            } else {
                mock_ui_item_fires++;
                *countdown = 10;
            }
        } else {
            *cur_item = -1;
        }
    } else {
        *countdown = (mock_ui_item_flags & 0x10U) ? 1 : 20;
        *prev_item = *cur_item;
    }
    return *cur_item;
}

int main(void) {
    WCHAR temp[MAX_PATH], ini[MAX_PATH];
    CHECK(GetTempPathW(MAX_PATH, temp) > 0);
    _snwprintf(ini, MAX_PATH, L"%ls\\reriff-test-vsync-%lu.ini", temp,
               (unsigned long)GetCurrentProcessId());
    DeleteFileW(ini);

    /* Missing file / key defaults to VSync (RR_FPS_VSYNC). */
    CHECK(rr_framerate_limit(ini) == RR_FPS_VSYNC);
    /* Legacy vsync=false/0/NO migrates to RR_FPS_UNLOCKED; true/1/YES stays RR_FPS_VSYNC. */
    CHECK(WritePrivateProfileStringW(L"graphics", L"vsync", L"false", ini));
    CHECK(rr_framerate_limit(ini) == RR_FPS_UNLOCKED);
    CHECK(WritePrivateProfileStringW(L"graphics", L"vsync", L"0", ini));
    CHECK(rr_framerate_limit(ini) == RR_FPS_UNLOCKED);
    CHECK(WritePrivateProfileStringW(L"graphics", L"vsync", L"NO", ini));
    CHECK(rr_framerate_limit(ini) == RR_FPS_UNLOCKED);
    CHECK(WritePrivateProfileStringW(L"graphics", L"vsync", L"true", ini));
    CHECK(rr_framerate_limit(ini) == RR_FPS_VSYNC);
    CHECK(WritePrivateProfileStringW(L"graphics", L"vsync", L"1", ini));
    CHECK(rr_framerate_limit(ini) == RR_FPS_VSYNC);
    CHECK(WritePrivateProfileStringW(L"graphics", L"vsync", L"YES", ini));
    CHECK(rr_framerate_limit(ini) == RR_FPS_VSYNC);
    /* New framerate_limit persistence, parsing, clamping, and legacy key cleanup. */
    CHECK(rr_save_framerate_limit(ini, 120));
    CHECK(rr_framerate_limit(ini) == 120);
    WCHAR ini_val[32];
    GetPrivateProfileStringW(L"graphics", L"framerate_limit", L"", ini_val, 32, ini);
    CHECK(!wcscmp(ini_val, L"120"));
    GetPrivateProfileStringW(L"graphics", L"vsync", L"missing", ini_val, 32, ini);
    CHECK(!wcscmp(ini_val, L"missing"));
    CHECK(rr_save_framerate_limit(ini, RR_FPS_UNLOCKED));
    CHECK(rr_framerate_limit(ini) == RR_FPS_UNLOCKED);
    GetPrivateProfileStringW(L"graphics", L"framerate_limit", L"", ini_val, 32, ini);
    CHECK(!wcscmp(ini_val, L"unlocked"));
    CHECK(rr_save_framerate_limit(ini, RR_FPS_VSYNC));
    CHECK(rr_framerate_limit(ini) == RR_FPS_VSYNC);
    GetPrivateProfileStringW(L"graphics", L"framerate_limit", L"", ini_val, 32, ini);
    CHECK(!wcscmp(ini_val, L"vsync"));
    CHECK(WritePrivateProfileStringW(L"graphics", L"framerate_limit", L"refresh", ini));
    CHECK(rr_framerate_limit(ini) == RR_FPS_VSYNC);
    CHECK(WritePrivateProfileStringW(L"graphics", L"framerate_limit", L"-1", ini));
    CHECK(rr_framerate_limit(ini) == RR_FPS_VSYNC);
    CHECK(WritePrivateProfileStringW(L"graphics", L"framerate_limit", L"0", ini));
    CHECK(rr_framerate_limit(ini) == RR_FPS_UNLOCKED);
    CHECK(WritePrivateProfileStringW(L"graphics", L"framerate_limit", L"90", ini));
    CHECK(rr_framerate_limit(ini) == 90);
    CHECK(WritePrivateProfileStringW(L"graphics", L"framerate_limit", L"10", ini));
    CHECK(rr_framerate_limit(ini) == RR_FPS_MIN);
    CHECK(WritePrivateProfileStringW(L"graphics", L"framerate_limit", L"5000", ini));
    CHECK(rr_framerate_limit(ini) == RR_FPS_MAX);
    CHECK(WritePrivateProfileStringW(L"graphics", L"framerate_limit", L"bogus", ini));
    CHECK(rr_framerate_limit(ini) == RR_FPS_VSYNC);
    DeleteFileW(ini);

    /* PresentationInterval override respects vsync_override and framerate limit. */
    D3DPRESENT_PARAMETERS params = {0};
    params.PresentationInterval = 0x12345678u;
    InterlockedExchange(&vsync_override, 0);
    vsync_set_framerate_limit(RR_FPS_UNLOCKED);
    CHECK(vsync_get_framerate_limit() == RR_FPS_UNLOCKED);
    vsync_apply_present_params(&params);
    CHECK(params.PresentationInterval == 0x12345678u);
    InterlockedExchange(&vsync_override, 1);
    vsync_apply_present_params(&params);
    CHECK(params.PresentationInterval == D3DPRESENT_INTERVAL_IMMEDIATE);
    vsync_set_framerate_limit(120);
    CHECK(vsync_get_framerate_limit() == 120);
    vsync_apply_present_params(&params);
    CHECK(params.PresentationInterval == D3DPRESENT_INTERVAL_IMMEDIATE);
    vsync_set_framerate_limit(RR_FPS_VSYNC);
    CHECK(vsync_get_framerate_limit() == RR_FPS_VSYNC);
    vsync_apply_present_params(&params);
    CHECK(params.PresentationInterval == D3DPRESENT_INTERVAL_DEFAULT);
    InterlockedExchange(&vsync_override, 0);

    /* vsync_frame_period: VSync ON forwards; VSync OFF snapshots per-frame slot and clamps. */
    vsync_period_original = mock_period_original;
    BYTE device[0x2d00];
    ZeroMemory(device, sizeof(device));
    *(DWORD *)(device + 0x28) = 10;
    *(DWORD *)(device + 0x2cd0) = 1; /* finished_slot = 1 ^ 1 = 0 */
    vsync_set_framerate_limit(RR_FPS_VSYNC);
    CHECK(fabsf(vsync_frame_period(device) - original_period_value) < 1e-6f);
    CHECK(original_period_calls == 1);
    CHECK(fabsf(*(float *)(device + 0x2c) - 60.0f) < 1e-4f);

    vsync_set_framerate_limit(RR_FPS_UNLOCKED);
    /* Empty slots fall back to original once for that frame number. */
    CHECK(fabsf(vsync_frame_period(device) - original_period_value) < 1e-6f);
    CHECK(original_period_calls == 2);
    CHECK(fabsf(*(float *)(device + 0x2c) - 60.0f) < 1e-4f);

    /* Same frame number stays cached even if slot changes mid-frame. */
    vsync_slot_ms[0] = 4.0f;
    vsync_slot_ms[1] = 20.0f;
    CHECK(fabsf(vsync_frame_period(device) - original_period_value) < 1e-6f);

    /* Advance frame counter: reads finished_slot = 0 -> 4.0ms -> 0.004s, FPS = 250. */
    *(DWORD *)(device + 0x28) = 11;
    CHECK(fabsf(vsync_frame_period(device) - 0.004f) < 1e-6f);
    CHECK(fabsf(*(float *)(device + 0x2c) - 250.0f) < 1e-3f);
    /* Mid-frame write to the active slot does not perturb the cached period. */
    vsync_slot_ms[0] = 50.0f;
    CHECK(fabsf(vsync_frame_period(device) - 0.004f) < 1e-6f);

    /* Clamping: below 0.25ms clamps to 0.25ms (4000 FPS), above 100ms clamps to 100ms (10 FPS). */
    *(DWORD *)(device + 0x28) = 12;
    *(DWORD *)(device + 0x2cd0) = 0; /* finished_slot = 1 */
    vsync_slot_ms[1] = 0.05f;
    CHECK(fabsf(vsync_frame_period(device) - 0.00025f) < 1e-7f);
    CHECK(fabsf(*(float *)(device + 0x2c) - 4000.0f) < 1e-1f);
    *(DWORD *)(device + 0x28) = 13;
    vsync_slot_ms[1] = 250.0f;
    CHECK(fabsf(vsync_frame_period(device) - 0.100f) < 1e-6f);
    CHECK(fabsf(*(float *)(device + 0x2c) - 10.0f) < 1e-4f);

    /* Toggling VSync back ON restores device+0x2c to 60.0f. */
    vsync_set_framerate_limit(RR_FPS_VSYNC);
    CHECK(fabsf(vsync_frame_period(device) - original_period_value) < 1e-6f);
    CHECK(fabsf(*(float *)(device + 0x2c) - 60.0f) < 1e-4f);

    /* 1 second of 300 FPS vs 60 FPS frames through 30.0f / device+0x2c both integrate to 30.0f. */
    float anim_60 = 0.0f;
    vsync_set_framerate_limit(RR_FPS_VSYNC);
    for (int f = 0; f < 60; f++) {
        *(DWORD *)(device + 0x28) = 100u + (DWORD)f;
        vsync_frame_period(device);
        anim_60 += 30.0f / *(float *)(device + 0x2c);
    }
    float anim_300 = 0.0f;
    vsync_set_framerate_limit(RR_FPS_UNLOCKED);
    for (int f = 0; f < 300; f++) {
        DWORD slot = (DWORD)f & 1U;
        *(DWORD *)(device + 0x2cd0) = slot ^ 1U;
        vsync_slot_ms[slot] = 1000.0f / 300.0f;
        *(DWORD *)(device + 0x28) = 200u + (DWORD)f;
        vsync_frame_period(device);
        anim_300 += 30.0f / *(float *)(device + 0x2c);
    }
    CHECK(fabsf(anim_60 - 30.0f) < 1e-3f);
    CHECK(fabsf(anim_300 - 30.0f) < 1e-3f);

    /* vsync_pace_unlocked: QPC measurement, >=0.25ms floor, vblank=1, shader time fixup. */
    BYTE backend[0xbf0];
    ZeroMemory(backend, sizeof(backend));
    LARGE_INTEGER freq, qpc0;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&qpc0);
    *(DWORD *)(backend + 0x488) = 1;
    *(float *)(backend + 0x4b4) = 16.666667f;
    *(DWORD *)(backend + 0x4c0) = qpc0.LowPart - (DWORD)(freq.QuadPart / 200); /* ~5ms ago */
    *(DWORD *)(backend + 0x4c8) = 2; /* prev frame had 2 vblanks */
    /* Simulate FUN_004a0f24 having already added prev_vblanks * refresh_ms * 0.001 */
    float start_shader = 1.0f;
    float engine_added = 2.0f * (*(float *)(backend + 0x4b4)) * 0.001f;
    *(float *)(backend + 0x4cc) = start_shader + engine_added;
    float paced = vsync_pace_unlocked(backend);
    CHECK(paced >= 4.5f && paced < 90.0f);
    CHECK(*(DWORD *)(backend + 0x4d4) == 1 && *(DWORD *)(backend + 0x4d8) == 1);
    CHECK(*(float *)(backend + 0xb90) == paced);
    CHECK(fabsf(vsync_slot_ms[1] - paced) < 1e-5f);
    float expected_shader = start_shader + paced * 0.001f;
    CHECK(fabsf(*(float *)(backend + 0x4cc) - expected_shader) < 1e-4f);

    /* Minimum 0.25ms floor when starting right now in Unlocked mode. */
    vsync_set_framerate_limit(RR_FPS_UNLOCKED);
    QueryPerformanceCounter(&qpc0);
    *(DWORD *)(backend + 0x488) = 0;
    *(DWORD *)(backend + 0x4c0) = qpc0.LowPart;
    *(DWORD *)(backend + 0x4c8) = 1;
    float floored = vsync_pace_unlocked(backend);
    CHECK(floored >= 0.25f);
    CHECK(*(DWORD *)(backend + 0x4d0) == 1 && *(DWORD *)(backend + 0x4d8) == 1);

    /* Capped framerate pacing (120 FPS = 8.333ms, 240 FPS = 4.167ms) + shader time alignment. */
    vsync_set_framerate_limit(120);
    QueryPerformanceCounter(&qpc0);
    *(DWORD *)(backend + 0x488) = 1;
    *(DWORD *)(backend + 0x4c0) = qpc0.LowPart;
    *(DWORD *)(backend + 0x4c8) = 1;
    *(float *)(backend + 0x4cc) = 2.0f + *(float *)(backend + 0x4b4) * 0.001f;
    float capped_120 = vsync_pace_unlocked(backend);
    CHECK(capped_120 >= 8.2f && capped_120 < 25.0f);
    CHECK(fabsf(*(float *)(backend + 0x4cc) - (2.0f + capped_120 * 0.001f)) < 1e-3f);
    vsync_set_framerate_limit(240);
    QueryPerformanceCounter(&qpc0);
    *(DWORD *)(backend + 0x488) = 0;
    *(DWORD *)(backend + 0x4c0) = qpc0.LowPart;
    *(DWORD *)(backend + 0x4c8) = 1;
    float capped_240 = vsync_pace_unlocked(backend);
    CHECK(capped_240 >= 4.0f && capped_240 < 20.0f);
    vsync_set_framerate_limit(RR_FPS_UNLOCKED);

    /* vsync_case2_hook: perturbs [backend + 0x250] only when interval mismatches. */
    vsync_case2_original = mock_case2_original;
    BYTE req[0x20];
    ZeroMemory(req, sizeof(req));
    *(DWORD *)(req + 0x18) = 4; /* samples */
    *(DWORD *)(backend + 0x250) = 4;
    *(DWORD *)(backend + 0x1ec) = D3DPRESENT_INTERVAL_DEFAULT;
    vsync_set_framerate_limit(RR_FPS_VSYNC);
    case2_calls = 0;
    CHECK(vsync_case2_hook(backend, req));
    CHECK(case2_calls == 1 && case2_saved_samples_during_call == 4);

    /* Mismatch + failure restores [backend + 0x250]. */
    vsync_set_framerate_limit(RR_FPS_UNLOCKED);
    case2_return_value = FALSE;
    CHECK(!vsync_case2_hook(backend, req));
    CHECK(case2_calls == 2 && case2_saved_samples_during_call == (4u ^ 1u));
    CHECK(*(DWORD *)(backend + 0x250) == 4);

    /* Mismatch + success completes reset with desired interval and real sample count. */
    case2_return_value = TRUE;
    CHECK(vsync_case2_hook(backend, req));
    CHECK(case2_calls == 3 && *(DWORD *)(backend + 0x250) == 4);
    CHECK(*(DWORD *)(backend + 0x1ec) == D3DPRESENT_INTERVAL_IMMEDIATE);

    /* vsync_ui_screen_tick: preserves 60Hz hold-repeat cadence across framerates. */
    vsync_ui_tick_original = mock_ui_tick_original;
    FakeUiScreen screen;
    ZeroMemory(&screen, sizeof(screen));
    *(int *)(screen.raw + 0x34) = -1;
    *(int *)(screen.raw + 0x3c) = -1;

    /* 1. VSync ON: exact vanilla 20-frame initial / 10-frame repeat cadence even at 600 FPS dt. */
    vsync_set_framerate_limit(RR_FPS_VSYNC);
    mock_ui_held_dir = 0x80;
    mock_ui_held_item = -1;
    mock_ui_item_flags = 0;
    mock_ui_dir_fires = 0;
    for (int i = 0; i < 61; i++)
        vsync_ui_screen_tick(&screen, 1.0f / 600.0f, 0, 0);
    CHECK(mock_ui_dir_fires == 6); /* tick 0 initial + ticks 20, 30, 40, 50, 60 = 5 repeats */

    /* Release direction. */
    mock_ui_held_dir = 0;
    vsync_ui_screen_tick(&screen, 1.0f / 600.0f, 0, 0);
    CHECK(*(int *)(screen.raw + 0x2c) == 0);

    /* 2. VSync OFF at 600 FPS (dt = 1/600) for ~1.0s: 1 initial + 5 repeats at ~200, 300, 400, 500,
     * 600. */
    vsync_set_framerate_limit(RR_FPS_UNLOCKED);
    mock_ui_held_dir = 0x80;
    mock_ui_dir_fires = 0;
    int first_repeat_tick = -1;
    for (int i = 0; i < 602; i++) {
        int before = mock_ui_dir_fires;
        vsync_ui_screen_tick(&screen, 1.0f / 600.0f, 0, 0);
        if (i > 0 && mock_ui_dir_fires > before && first_repeat_tick == -1)
            first_repeat_tick = i;
    }
    CHECK(first_repeat_tick >= 199 && first_repeat_tick <= 201);
    CHECK(mock_ui_dir_fires == 6); /* 1 initial + 5 repeats */

    /* 3. VSync OFF at 30 FPS (dt = 1/30) for 1.0s: catches up cleanly, never negative countdown. */
    vsync_reset_timing();
    ZeroMemory(&screen, sizeof(screen));
    *(int *)(screen.raw + 0x34) = -1;
    *(int *)(screen.raw + 0x3c) = -1;
    mock_ui_held_dir = 0;
    vsync_ui_screen_tick(&screen, 1.0f / 30.0f, 0, 0);
    mock_ui_held_dir = 0x80;
    mock_ui_dir_fires = 0;
    for (int i = 0; i < 31; i++) {
        vsync_ui_screen_tick(&screen, 1.0f / 30.0f, 0, 0);
        CHECK(*(int *)(screen.raw + 0x30) > 0);
    }
    CHECK(mock_ui_dir_fires == 6);

    /* 4. Direction release + immediate re-press resets accumulator to full 333ms initial delay. */
    vsync_ui_screen_tick(&screen, 1.0f / 120.0f, 0, 0);
    mock_ui_held_dir = 0;
    vsync_ui_screen_tick(&screen, 1.0f / 600.0f, 0, 0);
    mock_ui_held_dir = 0x40;
    mock_ui_dir_fires = 0;
    for (int i = 0; i < 195; i++)
        vsync_ui_screen_tick(&screen, 1.0f / 600.0f, 0, 0);
    CHECK(mock_ui_dir_fires == 1); /* only initial move; repeat hasn't fired before ~333ms */
    for (int i = 0; i < 15; i++)
        vsync_ui_screen_tick(&screen, 1.0f / 600.0f, 0, 0);
    CHECK(mock_ui_dir_fires == 2); /* first repeat fires right around ~333ms */

    /* 5. skip_input = 1: does not alter countdown or advance accumulator. */
    int saved_countdown = *(int *)(screen.raw + 0x30);
    float saved_accum = vsync_ui_slot(&screen)->accum;
    CHECK(vsync_ui_screen_tick(&screen, 0.5f, 1, 0) == -1);
    CHECK(*(int *)(screen.raw + 0x30) == saved_countdown);
    CHECK(fabsf(vsync_ui_slot(&screen)->accum - saved_accum) < 1e-6f);

    /* 6. Simultaneous held direction + held item (bump = 2) at 600 FPS: no premature fire. */
    vsync_reset_timing();
    ZeroMemory(&screen, sizeof(screen));
    *(int *)(screen.raw + 0x34) = -1;
    *(int *)(screen.raw + 0x3c) = -1;
    mock_ui_held_dir = 0x80;
    mock_ui_held_item = 42;
    mock_ui_item_flags = 0;
    mock_ui_dir_fires = 0;
    mock_ui_item_fires = 0;
    for (int i = 0; i < 30; i++)
        vsync_ui_screen_tick(&screen, 1.0f / 600.0f, 0, 0);
    CHECK(mock_ui_dir_fires == 1 && mock_ui_item_fires == 0);

    /* 7. Held item activation repeat at 600 FPS: repeats at 60Hz-equivalent cadence, not 600Hz. */
    vsync_reset_timing();
    ZeroMemory(&screen, sizeof(screen));
    *(int *)(screen.raw + 0x34) = -1;
    *(int *)(screen.raw + 0x3c) = -1;
    mock_ui_held_dir = 0;
    mock_ui_held_item = 99;
    mock_ui_item_flags = 0x20; /* 4-frame repeat after 20-frame initial delay */
    mock_ui_item_fires = 0;
    for (int i = 0; i < 600; i++)
        vsync_ui_screen_tick(&screen, 1.0f / 600.0f, 0, 0);
    CHECK(mock_ui_item_fires >= 9 && mock_ui_item_fires <= 11); /* ~10 repeats in 1s, not ~145 */

    /* validate_vsync against synthetic PE image matching the Game.exe signatures. */
    BYTE *img = VirtualAlloc(NULL, 0x600000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    CHECK(img);
    uintptr_t fake_base = 0x12340000u;
    *(DWORD *)(img + 0x5fbf58) = (DWORD)(fake_base + 0x92a50);
    img[0x92a50] = 0xa1;
    *(DWORD *)(img + 0x92a51) = (DWORD)(fake_base + 0x7fcc44);
    static const BYTE period_fld[] = {0xd9, 0x80, 0xb4, 0x04, 0x00, 0x00};
    memcpy(img + 0x92a55, period_fld, sizeof(period_fld));
    static const BYTE case2_bytes[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x70};
    memcpy(img + 0xa1cd0, case2_bytes, sizeof(case2_bytes));
    static const BYTE sample_cmp[] = {0x3b, 0x87, 0x50, 0x02, 0x00, 0x00, 0x75, 0x0e};
    memcpy(img + 0xa1d22, sample_cmp, sizeof(sample_cmp));
    static const BYTE pace_bytes[] = {0x8d, 0x84, 0x24, 0x98, 0x00, 0x00, 0x00};
    memcpy(img + 0xa1528, pace_bytes, sizeof(pace_bytes));
    static const BYTE resume_bytes[] = {0xf3, 0x0f, 0x58, 0x8e, 0x84, 0x0b, 0x00, 0x00};
    memcpy(img + 0xa17c5, resume_bytes, sizeof(resume_bytes));
    static const BYTE device_fps_bytes[] = {0xf3, 0x0f, 0x10, 0x80, 0xb4, 0x04, 0x00, 0x00, 0xf3,
                                            0x0f, 0x5e, 0xc8, 0xf3, 0x0f, 0x11, 0x4f, 0x2c};
    memcpy(img + 0x91b44, device_fps_bytes, sizeof(device_fps_bytes));
    static const BYTE anim_fps_bytes[] = {0x8b, 0x46, 0x24, 0x0f, 0x28, 0xca,
                                          0xf3, 0x0f, 0x5e, 0x4e, 0x2c};
    memcpy(img + 0x1153a0, anim_fps_bytes, sizeof(anim_fps_bytes));
    static const BYTE ui_tick_bytes[] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf0};
    memcpy(img + 0x8ec40, ui_tick_bytes, sizeof(ui_tick_bytes));
    static const BYTE ui_dir_repeat[] = {0xff, 0x4f, 0x30, 0x0f, 0x85, 0xaa, 0x02, 0x00, 0x00};
    memcpy(img + 0x8f10e, ui_dir_repeat, sizeof(ui_dir_repeat));
    static const BYTE ui_item_repeat[] = {0xff, 0x4f, 0x30, 0x75, 0x73};
    memcpy(img + 0x8f3e2, ui_item_repeat, sizeof(ui_item_repeat));
    CHECK(validate_vsync(img, fake_base));
    img[0xa1528] ^= 0xff;
    CHECK(!validate_vsync(img, fake_base));
    img[0xa1528] ^= 0xff;
    img[0xa17c5] ^= 0xff;
    CHECK(!validate_vsync(img, fake_base));
    img[0xa17c5] ^= 0xff;
    img[0x8ec40] ^= 0xff;
    CHECK(!validate_vsync(img, fake_base));
    img[0x8ec40] ^= 0xff;
    img[0x1153a0] ^= 0xff;
    CHECK(!validate_vsync(img, fake_base));
    img[0x1153a0] ^= 0xff;
    CHECK(validate_vsync(img, fake_base));
    VirtualFree(img, 0, MEM_RELEASE);

    puts("PASS: vsync ini defaults/persistence, PresentationInterval override, unlocked frame "
         "period "
         "slot/clamping, device FPS sync, QPC pacer and shader time alignment, RequestCase2 "
         "early-out bypass, UI hold-repeat dt pacing, and binary guard");
    return 0;
}
