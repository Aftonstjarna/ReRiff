#include "engine_menu.c"
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c);                                        \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)
static int ticks, enters, observations, event, state_seen, forced, shown, hud_toggles, audio_pauses,
    audio_resumes;
static BYTE *fake_hud;
static void __cdecl observe(int kind, int state) {
    observations++;
    event = kind;
    state_seen = state;
}
static void __thiscall tick(void *self) {
    (void)self;
    ticks++;
}
static void __thiscall enter(void *self, int state) {
    (void)self;
    (void)state;
    enters++;
}
static void __thiscall force_visible(void *self, int view, BYTE visible) {
    (void)self;
    if (view >= 0 && view < 4 && visible)
        forced++;
}
static void __thiscall on_visible(void *self, int view, BYTE visible) {
    (void)self;
    if (view >= 0 && view < 4 && visible)
        shown++;
}
static void __cdecl toggle_hud(void) {
    if (fake_hud) {
        *fake_hud = *fake_hud ? 0 : 1;
        hud_toggles++;
    }
}
static void __cdecl set_hud_visible(BYTE visible) {
    if (fake_hud)
        *fake_hud = visible ? 1 : 0;
    hud_toggles++;
}
static void __thiscall audio_pause(void *self) {
    (void)self;
    audio_pauses++;
}
static void __thiscall audio_resume(void *self) {
    (void)self;
    audio_resumes++;
}
static int dof_calls, dof_enable, bloom_calls, bloom_enable;
static float dof_focal, bloom_intensity;
static void __thiscall fake_dof(void *device, BYTE enable, float focal, float focus_near,
                                float focus_far, float a, float b, float c, int view) {
    (void)device;
    (void)focus_near;
    (void)focus_far;
    (void)a;
    (void)b;
    (void)c;
    (void)view;
    dof_calls++;
    dof_enable = enable;
    dof_focal = focal;
}
static void __thiscall fake_bloom(void *device, BYTE enable, PostFxColour colour, float intensity,
                                  int view) {
    (void)device;
    (void)colour;
    (void)view;
    bloom_calls++;
    bloom_enable = enable;
    bloom_intensity = intensity;
}
int main(void) {
    BYTE *base = VirtualAlloc(NULL, 0x900000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    CHECK(base);
    postfx_hooks_wanted = FALSE;
    CHECK(install_scrobbler(base));
    postfx_hooks_wanted = TRUE;
    CHECK(!ReRiffConfigureScrobbler(NULL));
    CHECK(ReRiffConfigureScrobbler(observe));
    CHECK(!ReRiffConfigureScrobbler(observe));
    void **table = (void **)(base + 0x7a399c);
    table[2] = base + 0x21ef04;
    table[3] = base + 0x21f01f;
    CHECK(!install_scrobbler(base) && table[2] == base + 0x21ef04);
    base[0x21ef04] = base[0x21f01f] = 0xff;
    base[0x21ef05] = base[0x21f020] = 0x25;
    *(DWORD *)(base + 0x21ef06) = (DWORD)(base + 0x7a39f8);
    *(DWORD *)(base + 0x21f021) = (DWORD)(base + 0x7a39fc);
    CHECK(install_scrobbler(base));
    CHECK(table[2] == (void *)scrobble_enter && table[3] == (void *)scrobble_tick);
    scrobble_enter_original = enter;
    scrobble_tick_original = tick;
    scrobble_enter(base, 45);
    CHECK(enters == 1 && observations == 1 && event == 1 && state_seen == 45);
    scrobble_last_tick = GetTickCount() - 251;
    scrobble_tick(base);
    CHECK(ticks == 1 && observations == 2 && event == 0);
    scrobble_last_tick = GetTickCount();
    scrobble_tick(base);
    CHECK(ticks == 2 && observations == 2);
    reward_race_original = enter;
    progression_domain_active = FALSE;
    reward_race_enter(base, 0);
    CHECK(enters == 2 && observations == 3 && event == 2);
    BYTE *manager = VirtualAlloc(NULL, 64, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    BYTE *volume = VirtualAlloc(NULL, 320, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    void **items = VirtualAlloc(NULL, 8, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    CHECK(manager && volume && items);
    items[0] = volume;
    *(void ***)(manager + 28) = items;
    *(void ***)(manager + 32) = items + 1;
    race_culling_force_visible = force_visible;
    race_culling_on_visible = on_visible;
    race_culling_apply(manager, TRUE);
    for (int view = 0; view < 12; view++)
        CHECK(((WORD *)(volume + 124))[view] == 1);
    CHECK(forced == 4 && shown == 4);
    race_culling_apply(manager, FALSE);
    CHECK(forced == 4 && shown == 4);
    race_culling_apply(NULL, TRUE);
    CHECK(forced == 4 && shown == 4);
    VirtualFree(items, 0, MEM_RELEASE);
    VirtualFree(volume, 0, MEM_RELEASE);
    VirtualFree(manager, 0, MEM_RELEASE);
    void *race = base + 0x100000, *camera_manager = base + 0x110000, *set = base + 0x112000,
         *viewport = base + 0x114000, *camera = base + 0x116000;
    *(void **)(base + 0x7d6668) = race;
    *(void **)(base + 0x7cb408) = camera_manager;
    ((void **)camera_manager)[0] = set;
    *(void **)((BYTE *)set + 8) = viewport;
    *(void **)((BYTE *)viewport + 428) = camera;
    float *matrix = (float *)((BYTE *)camera + 68);
    for (int i = 0; i < 12; i++)
        matrix[i] = 0;
    matrix[0] = matrix[4] = matrix[8] = matrix[9] = 1.0f;
    fake_hud = base + 0x7a2f48;
    *fake_hud = 1;
    race_hud_toggle = toggle_hud;
    race_hud_set_visible = set_hud_visible;
    void *audio = base + 0x120000, *source = base + 0x122000, *audio_vtable = base + 0x124000;
    *(void **)(base + 0x7e750c) = audio;
    *(void **)((BYTE *)audio + 100) = source;
    *((BYTE *)audio + 109) = 0;
    ((void **)audio_vtable)[0] = audio_resume;
    ((void **)audio_vtable)[1] = audio_pause;
    *(void **)source = audio_vtable;
    CHECK(race_photo_begin(base));
    CHECK(race_photo_active && race_photo_paused_by_us && race_photo_hud_hidden &&
          race_photo_music_paused);
    CHECK(*((BYTE *)race + 12) == 1 && *fake_hud == 0 && hud_toggles == 1 && audio_pauses == 1 &&
          *((BYTE *)audio + 109) == 1);
    race_photo_end(base, TRUE);
    CHECK(!race_photo_active && !race_photo_paused_by_us && !race_photo_hud_hidden &&
          !race_photo_music_paused);
    CHECK(*((BYTE *)race + 12) == 0 && *fake_hud == 1 && hud_toggles == 2 && audio_resumes == 1 &&
          *((BYTE *)audio + 109) == 0);
    void *device = base + 0x130000;
    void **device_vtable = (void **)(base + 0x132000);
    *(void **)(base + 0x80d408) = device;
    *(void **)device = device_vtable;
    ((void **)device_vtable)[58] = (void *)fake_dof;
    ((void **)device_vtable)[70] = (void *)fake_bloom;
    postfx_loaded = TRUE;
    postfx_installed = FALSE;
    postfx_dof_enabled = TRUE;
    postfx_bloom_enabled = TRUE;
    CHECK(postfx_install(base));
    CHECK(((void **)device_vtable)[58] == (void *)postfx_dof_hook &&
          ((void **)device_vtable)[70] == (void *)postfx_bloom_hook);
    postfx_dof_hook(device, 1, 1.5f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 0);
    CHECK(dof_calls == 1 && dof_enable == 1 && dof_focal == 1.5f);
    postfx_set_dof(FALSE);
    postfx_dof_hook(device, 1, 1.5f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 0);
    CHECK(dof_calls == 2 && dof_enable == 0 && dof_focal == 0.0f);
    PostFxColour colour = {1, 1, 1, 1};
    postfx_bloom_hook(device, 1, colour, 0.7f, 0);
    CHECK(bloom_calls == 1 && bloom_enable == 1 && bloom_intensity == 0.7f);
    postfx_set_bloom(FALSE);
    postfx_bloom_hook(device, 1, colour, 0.7f, 0);
    CHECK(bloom_calls == 2 && bloom_enable == 0 && bloom_intensity == 0.0f);
    VirtualFree(base, 0, MEM_RELEASE);
    puts("PASS: Last.fm race guards, native forwarding, throttling, pause entry, completion, "
         "culling visibility, photo pause/HUD state and post-effect hooks independent of "
         "progression");
    return 0;
}
