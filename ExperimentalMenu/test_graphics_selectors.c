/* Standalone regression for Graphics menu rows, native navigation ring,
 * overflow reel scrolling, and press/hold/release selector focus.
 * Runs with in-process UI/menu/reel mocks and zero Game.exe dependency. */
#include "engine_menu.c"
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c);                                        \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static BYTE screen[700], rows[256][1024], sprites[64][512];
static void *vtable[27], *item_methods[49];
static void **item_vtable = item_methods + 1;
static int delegated, initialized, cleaned, ticked, focused, created, added, removed;
static int sprites_created, colours, thumb_colours;
static void *colour_watch;
static float watched_colour[4];
static void *fake_ui = screen;
static BOOL testing_graphics_reel;

static BYTE graphics_test_menu[512], graphics_test_items[7][1024];

typedef struct FakeReel {
    BYTE object[532];
    void *children[16];
    int count, maximum, selection;
} FakeReel;
static void *fake_reel_table[37];
static int constructed, destroyed, bars, ticks;
static int aa_attach_calls;

static BOOL mock_aa_attach(void) {
    aa_attach_calls++;
    return TRUE;
}
static void __thiscall mock_init(void *self, void *up, void *low) {
    (void)self;
    (void)up;
    (void)low;
    initialized++;
}
static void __thiscall mock_cleanup(void *self, void *up, void *low) {
    (void)self;
    (void)up;
    (void)low;
    cleaned++;
}
static void __thiscall mock_tick(void *self) {
    (void)self;
    ticked++;
}
static void __thiscall mock_enable(void *self, BYTE enabled) {
    ui_item_set_input_mask(self, enabled ? ui_screen_input_mask(screen) : 0U);
}
static void __thiscall mock_visible(void *self, BYTE visible) {
    *((BYTE *)self + 372) = (*((BYTE *)self + 372) & ~1) | !!visible;
}
static void __thiscall mock_colour(void *self, const float *value) {
    if (self && self == aa_knob)
        thumb_colours++;
    if (self == colour_watch && value)
        memcpy(watched_colour, value, sizeof(watched_colour));
    colours++;
}
static void __thiscall mock_menu_colour(void *self, int id, const float *value) {
    (void)self;
    (void)id;
    (void)value;
}
static void __thiscall mock_scale(void *self, const float *value) {
    ((float *)self)[43] = value[0];
    ((float *)self)[44] = value[1];
}
static void __thiscall mock_def(void *self, unsigned id) {
    ((unsigned *)self)[100] = id;
}
static void __thiscall mock_origin(void *self, unsigned id) {
    ((unsigned *)self)[101] = id;
}
static void __thiscall mock_position(void *self, const float *pos) {
    ((float *)self)[8] = pos[0];
    ((float *)self)[9] = pos[1];
}
static void *__thiscall mock_sprite(void *ui, int id, const float *pos, int origin, int item_id) {
    (void)ui;
    if (sprites_created >= 64)
        abort();
    void *sprite = sprites[sprites_created++];
    ZeroMemory(sprite, 512);
    *(void ***)sprite = item_vtable;
    ui_item_set_id(sprite, item_id);
    ui_item_set_confirm_mask(sprite, 1);
    *((BYTE *)sprite + 372) = 0x0f;
    ui_item_set_size(sprite, 300, 1);
    mock_def(sprite, id);
    mock_origin(sprite, origin);
    mock_position(sprite, pos);
    return sprite;
}
static void *__thiscall mock_button_sprite(void *ui, int sprite, int id, DWORD mask,
                                           const float *point, int origin) {
    void *button = mock_sprite(ui, sprite, point, origin, id);
    ui_item_set_flag(button, 6U);
    ui_item_set_shortcut(button, mask);
    return button;
}
static void __thiscall mock_graphics_input(void *menu, int selection) {
    delegated = selection;
    if (selection == 4)
        *((BYTE *)menu + 305) = !*((BYTE *)menu + 305);
}
static void *__thiscall mock_blank(void *ui, int id, DWORD shortcut, const float *pos,
                                   const float *size) {
    void *button = mock_sprite(ui, 0, pos, 4, id);
    ui_item_set_size(button, size[0], size[1]);
    ui_item_set_shortcut(button, shortcut);
    return button;
}
static void __thiscall mock_raw(void *text, const WCHAR *value) {
    wcsncpy((WCHAR *)((BYTE *)text + 512), value, 250);
    ((float *)text)[12] = (float)wcslen(value) * 8;
}
static void __thiscall mock_focus(void *self, int id) {
    (void)self;
    focused = id;
}
static void __thiscall mock_menu_focus(void *self, int id) {
    ((RrUiMenu *)self)->focus_id = id;
}

static void *sim_items[64];
static int sim_item_count;
static BOOL sim_active;

static void sim_set_state(void *item, int new_state) {
    int *words = (int *)item;
    if (new_state == 1 && !(*((BYTE *)item + 372) & 4))
        new_state = 0;
    if (new_state == words[4])
        return;
    words[4] = new_state;
    if (new_state == 1 || (new_state == 2 && (*((BYTE *)item + 372) & 4))) {
        for (int i = 0; i < sim_item_count; i++)
            if (sim_items[i] != item && ((int *)sim_items[i])[4] == 1)
                ((int *)sim_items[i])[4] = 0;
    }
}
static void __thiscall sim_set_focus(void *scr, int id) {
    (void)scr;
    focused = id;
    for (int i = 0; i < sim_item_count; i++) {
        void *item = sim_items[i];
        if (ui_item_id(item) == id) {
            if (((int *)item)[4] != 3)
                sim_set_state(item, 1);
            return;
        }
    }
}
static int sim_get_focus_id(void) {
    for (int i = 0; i < sim_item_count; i++) {
        void *item = sim_items[i];
        int st = ((int *)item)[4];
        if (st == 1 || (st == 2 && (*((BYTE *)item + 372) & 4)))
            return ui_item_id(item);
    }
    return -1;
}
static void sim_screen_tick(void *gm, DWORD held, DWORD pressed) {
    /* 1. FUN_004441e0 release pass: held shortcut/confirm dropped -> state 0. */
    for (int i = 0; i < sim_item_count; i++) {
        int *words = (int *)sim_items[i];
        if (words[0x59] == 1 || words[0x59] == 2) {
            if (((DWORD)words[0x5b] & held) == 0) {
                sim_set_state(sim_items[i], 0);
                words[0x59] = 0;
            }
        }
    }
    /* 2. Confirm pass on focused item (FUN_004459b0): Confirm/Enter/A mask at [18]. */
    int activated = -1;
    for (int i = 0; i < sim_item_count; i++) {
        void *item = sim_items[i];
        int *words = (int *)item;
        DWORD hit = (DWORD)words[18] & pressed;
        if (words[4] == 1 && (*((BYTE *)item + 372) & 4) && ui_item_input_mask(item) && hit) {
            words[0x59] = 2;
            words[0x5b] = (int)hit;
            sim_set_state(item, 2);
            activated = ui_item_id(item);
            break;
        }
    }
    /* 3. Shortcut pass (FUN_00447cd0): Left/Right/Up/Down shortcut mask at +64. */
    if (activated == -1) {
        for (int i = 0; i < sim_item_count; i++) {
            void *item = sim_items[i];
            int *words = (int *)item;
            DWORD hit = ui_item_shortcut(item) & pressed;
            if ((ui_item_flags(item) & 1) && ui_item_input_mask(item) && words[0x59] == 0 && hit) {
                words[0x59] = 1;
                words[0x5b] = (int)hit;
                sim_set_state(item, 2);
                activated = ui_item_id(item);
                break;
            }
        }
    }
    /* 4. gaMenu::mainTick focus sync + input dispatch + aa_graphics_tick. */
    int fid = sim_get_focus_id();
    if (ui_menu_focus_id(gm) != fid)
        mock_menu_focus(gm, fid);
    if (activated != -1)
        aa_graphics_input(gm, activated);
    aa_graphics_tick(gm);
}

static void *__cdecl mock_create(const WCHAR *text, float x, float y, unsigned font, int h, int v,
                                 float size, BOOL wrap, float spacing, BOOL a, BOOL b) {
    (void)font;
    (void)h;
    (void)v;
    (void)size;
    (void)wrap;
    (void)spacing;
    (void)a;
    (void)b;
    if (created >= 256)
        return NULL;
    BYTE *row = rows[created++];
    ZeroMemory(row, 1024);
    *(void ***)row = item_vtable;
    ui_item_set_confirm_mask(row, 1);
    row[372] = 0x0f;
    ((float *)row)[8] = x;
    ((float *)row)[9] = y;
    mock_raw(row, text);
    return row;
}
static void __thiscall mock_add(void *parent, void *row) {
    if (((int *)row)[1] != 1)
        abort();
    if (sim_active && parent == screen && sim_item_count < 64)
        sim_items[sim_item_count++] = row;
    added++;
}
static void __thiscall mock_remove(void *parent, void *row) {
    if (((int *)row)[1] != 2)
        abort();
    if (sim_active && parent == screen) {
        for (int i = 0; i < sim_item_count; i++)
            if (sim_items[i] == row) {
                for (int j = i + 1; j < sim_item_count; j++)
                    sim_items[j - 1] = sim_items[j];
                sim_item_count--;
                break;
            }
    }
    ((int *)row)[1] -= 2;
    removed++;
}
static void __thiscall mock_graphics_menu_item(void *item, BYTE enabled) {
    BYTE *flags = (BYTE *)item + 372;
    *flags = (*flags & ~2) | (enabled ? 2 : 0);
}
static BOOL graphics_cycle(void **items, int count, int start, int field, const int *expected,
                           int steps) {
    int id = start;
    for (int step = 0; step < steps; step++) {
        void *item = NULL;
        for (int i = 0; i < count; i++)
            if (ui_item_id(items[i]) == id)
                item = items[i];
        if (!item || ((int *)item)[38] != 1)
            return FALSE;
        id = ((int *)item)[field];
        if (id != expected[step])
            return FALSE;
    }
    return TRUE;
}
static float *__cdecl mock_resolution(float *out, int screen_id) {
    if (screen_id)
        abort();
    out[0] = 1920;
    out[1] = 1080;
    return out;
}
static void *__cdecl mock_allocate(size_t size) {
    if (size != 532)
        abort();
    return calloc(1, sizeof(FakeReel));
}
static void *__cdecl mock_reel_ctor(void *self, void *parent, float spacing, int direction) {
    (void)parent;
    if (spacing != graphics_gap || direction != 1)
        abort();
    *(void ***)self = fake_reel_table;
    constructed++;
    return self;
}
static void *__thiscall mock_reel_delete(void *self, unsigned flag) {
    FakeReel *r = self;
    if (flag != 1 || ((int *)self)[1] != 0)
        abort();
    for (int i = 0; i < r->count; i++) {
        if (((int *)r->children[i])[1] != 1)
            abort();
        ((int *)r->children[i])[1]--;
    }
    free(self);
    destroyed++;
    return NULL;
}
static void __cdecl mock_reel_add(void *self, void *row, void *screen_arg) {
    FakeReel *r = self;
    if (screen_arg || r->count >= 16 || ((int *)row)[1] != 1)
        abort();
    r->children[r->count++] = row;
}
static void __cdecl mock_reel_limit(void *self, int visible) {
    FakeReel *r = self;
    r->maximum = r->count - visible;
}
static void __cdecl mock_reel_tick(void *self) {
    (void)self;
    ticks++;
}
static void __cdecl mock_reel_move(void *self, int first, float *time) {
    FakeReel *r = self;
    if (!time || *time != 0)
        abort();
    r->selection = clamp_index(first, 0, r->maximum);
}
static int __cdecl mock_reel_selection(void *self) {
    return ((FakeReel *)self)->selection;
}
static void __cdecl mock_reel_bar(void *self, float x, float top, float bottom, int pc,
                                  float *width) {
    (void)self;
    if (!(x > 0 && bottom > top) || pc != 1 || width)
        abort();
    bars++;
}

int main(void) {
    CHECK(GetTempPathW(MAX_PATH, config_path));
    wcscat(config_path, L"reriff-graphics-selectors-test.ini");
    DeleteFileW(config_path);
    wcscpy(log_path, config_path);
    wcscat(log_path, L".log");
    DeleteFileW(log_path);

    enable_input = mock_enable;
    raw_text = mock_raw;
    create_text = mock_create;
    menu_item = mock_graphics_menu_item;
    add_item = mock_add;
    add_screen = mock_add;
    remove_screen = mock_remove;
    set_focus = mock_focus;
    create_sprite = mock_sprite;
    create_blank_button = mock_blank;
    ui_instance = &fake_ui;
    sprite_def = mock_def;
    sprite_origin = mock_origin;
    sprite_position = mock_position;
    native_resolution = mock_resolution;
    game_allocate = mock_allocate;
    reel_ctor = mock_reel_ctor;
    reel_add = mock_reel_add;
    reel_limit = mock_reel_limit;
    reel_tick = mock_reel_tick;
    reel_move = mock_reel_move;
    reel_selection = mock_reel_selection;
    reel_bar = mock_reel_bar;
    fake_reel_table[0] = (void *)mock_reel_delete;
    reel_vtable = fake_reel_table;
    item_vtable[3] = (void *)mock_visible;
    item_vtable[4] = (void *)mock_colour;
    item_vtable[9] = (void *)mock_scale;
    vtable[25] = (void *)mock_menu_focus;
    ((RrUiScreen *)screen)->input_mask = 1;

    void *gm = graphics_test_menu;
    *(void ***)gm = vtable;
    ((RrUiMenu *)gm)->screen = (RrUiScreen *)screen;
    ((float *)gm)[14] = ((float *)gm)[15] = 0.5f;
    for (int i = 0; i < 7; i++) {
        *(void ***)graphics_test_items[i] = item_vtable;
        ui_item_set_size(graphics_test_items[i], 300, 64);
        graphics_test_items[i][372] = 1;
    }
    for (int i = 0; i < 4; i++)
        ((void **)gm)[62 + i] = graphics_test_items[i];
    ((void **)gm)[66] = graphics_test_items[6];
    ((void **)gm)[73] = graphics_test_items[4];
    void *resolution_text = graphics_test_items[5];
    ((void **)gm)[70] = &resolution_text;
    ((void **)gm)[71] = &resolution_text + 1;
    ((float *)graphics_test_items[0])[8] = 1370;
    ((float *)graphics_test_items[0])[9] = 580;
    ((float *)graphics_test_items[2])[9] = 500;
    ((float *)graphics_test_items[3])[9] = 500;
    ((float *)graphics_test_items[2])[8] = 550;
    ((float *)graphics_test_items[3])[8] = 1370;
    ((float *)graphics_test_items[4])[8] = 550;
    ((float *)graphics_test_items[4])[9] = 580;
    ((float *)graphics_test_items[5])[9] = 500;
    ui_item_set_id(graphics_test_items[0], 4);
    ui_item_set_id(graphics_test_items[6], 3);
    ui_item_set_id(graphics_test_items[2], 1);
    ui_item_set_id(graphics_test_items[3], 2);
    for (int i = 0; i < 7; i++)
        for (int field = 39; field <= 42; field++)
            ((int *)graphics_test_items[i])[field] = -1;
    ui_item_set_vertical_nav(graphics_test_items[0], 1, 1);
    ui_item_set_vertical_nav(graphics_test_items[2], 4, 4);
    ui_item_set_vertical_nav(graphics_test_items[3], 4, 4);
    graphics_init_original = mock_init;
    graphics_cleanup_original = mock_cleanup;
    graphics_tick_original = mock_tick;
    graphics_input_original = mock_graphics_input;
    graphics_button_sprite = mock_button_sprite;
    graphics_colour_original = mock_menu_colour;
    attach_antialiasing = mock_aa_attach;
    aa_requested = aa_fault = 0;
    focused = ((RrUiMenu *)gm)->focus_id = -1;
    aa_graphics_init(gm, NULL, NULL);
    CHECK(initialized == 1 && focused == 1 && ui_menu_focus_id(gm) == 1);
    CHECK(((int *)graphics_test_items[2])[40] == BORDERLESS_CONTROL_ID);
    CHECK((*((BYTE *)graphics_test_items[6] + 372) & 2) != 0);
    CHECK(aa_label && aa_bar && aa_knob && !aa_pending && ui_item_id(aa_label) == AA_CONTROL_ID);
    CHECK(framerate_label && framerate_left && framerate_right &&
          framerate_pending == RR_FPS_VSYNC &&
          ui_item_id(framerate_label) == FRAMERATE_CONTROL_ID &&
          ui_item_id(framerate_left) == FRAMERATE_LEFT_ID &&
          ui_item_id(framerate_right) == FRAMERATE_RIGHT_ID);
    CHECK(((unsigned *)framerate_left)[100] == 59 && ((unsigned *)framerate_right)[100] == 60);
    CHECK(ui_item_confirm_mask(framerate_label) == 0 && ui_item_confirm_mask(framerate_left) == 0 &&
          ui_item_confirm_mask(framerate_right) == 0);
    CHECK(ui_item_confirm_mask(borderless_label) == 0 && ui_item_confirm_mask(borderless_bar) == 0 &&
          ui_item_confirm_mask(borderless_knob) == 0);
    CHECK(resolution_hover && ui_item_id(resolution_hover) == RESOLUTION_FOCUS_ID);
    CHECK(ui_item_confirm_mask(resolution_hover) == 0 && ((int *)resolution_hover)[39] == 3);
    CHECK(ui_item_x(resolution_hover) == 960 && ui_item_y(resolution_hover) == 125);
    CHECK(graphics_visible == 6 && !graphics_reel);
    CHECK(recent_limit_label && recent_limit_left && recent_limit_right && recent_limit_restart &&
          recent_limit_pending == 0);
    CHECK(ui_item_confirm_mask(recent_limit_label) == 0 &&
          ui_item_confirm_mask(recent_limit_left) == 0 &&
          ui_item_confirm_mask(recent_limit_right) == 0);
    CHECK(!ui_item_input_mask(recent_limit_restart));

    ((RrUiMenu *)gm)->focus_id = RECENT_LIMIT_ID;
    aa_graphics_input_state(gm);
    CHECK(ui_item_shortcut(recent_limit_left) == 256 &&
          ui_item_shortcut(recent_limit_right) == 512);
    CHECK(!ui_item_shortcut(graphics_test_items[2]) && !ui_item_shortcut(graphics_test_items[3]));
    aa_graphics_input(gm, RECENT_RIGHT_ID);
    CHECK(recent_limit_pending == 20 && graphics_dirty(gm) && focused == RECENT_LIMIT_ID &&
          ui_menu_focus_id(gm) == RECENT_LIMIT_ID);
    aa_graphics_input(gm, RECENT_RIGHT_ID);
    CHECK(recent_limit_pending == 50);
    aa_graphics_input(gm, RECENT_RIGHT_ID);
    CHECK(recent_limit_pending == 100);
    aa_graphics_input(gm, RECENT_RIGHT_ID);
    CHECK(recent_limit_pending == 0);
    aa_graphics_input(gm, RECENT_LEFT_ID);
    CHECK(recent_limit_pending == 100 && focused == RECENT_LIMIT_ID &&
          ui_menu_focus_id(gm) == RECENT_LIMIT_ID);
    CHECK(recent_limit_save());
    CHECK(GetPrivateProfileIntW(L"graphics", L"recent_tracks_limit", 0, config_path) == 100);
    recent_limit_pending = 20;
    graphics_save_prompt_result(gm, 0);
    CHECK(recent_limit_pending == 100);
    recent_limit_pending = 0;
    CHECK(recent_limit_save());

    CHECK(ui_item_width(resolution_hover) == 520 && ui_item_height(resolution_hover) == 56);
    void *nav_items[12] = {recent_limit_label, graphics_test_items[2], graphics_test_items[3],
                           borderless_label,   borderless_bar,         borderless_knob,
                           aa_label,           framerate_label,        framerate_left,
                           framerate_right,    graphics_test_items[6], ui_slider_label};
    const int down_cycle[] = {BORDERLESS_CONTROL_ID,
                              AA_CONTROL_ID,
                              FRAMERATE_CONTROL_ID,
                              UI_SCALE_CONTROL_ID,
                              RECENT_LIMIT_ID,
                              3,
                              1,
                              BORDERLESS_CONTROL_ID,
                              AA_CONTROL_ID,
                              FRAMERATE_CONTROL_ID,
                              UI_SCALE_CONTROL_ID,
                              RECENT_LIMIT_ID,
                              3,
                              1};
    const int up_cycle[] = {3,
                            RECENT_LIMIT_ID,
                            UI_SCALE_CONTROL_ID,
                            FRAMERATE_CONTROL_ID,
                            AA_CONTROL_ID,
                            BORDERLESS_CONTROL_ID,
                            1,
                            3,
                            RECENT_LIMIT_ID,
                            UI_SCALE_CONTROL_ID,
                            FRAMERATE_CONTROL_ID,
                            AA_CONTROL_ID,
                            BORDERLESS_CONTROL_ID,
                            1};
    CHECK(graphics_cycle(nav_items, 12, 1, 40, down_cycle, 14));
    CHECK(graphics_cycle(nav_items, 12, 2, 40, down_cycle, 14));
    CHECK(graphics_cycle(nav_items, 12, 1, 39, up_cycle, 14));
    CHECK(graphics_cycle(nav_items, 12, 2, 39, up_cycle, 14));
    const int from_apply_down[] = {1,
                                   BORDERLESS_CONTROL_ID,
                                   AA_CONTROL_ID,
                                   FRAMERATE_CONTROL_ID,
                                   UI_SCALE_CONTROL_ID,
                                   RECENT_LIMIT_ID,
                                   3};
    const int from_apply_up[] = {RECENT_LIMIT_ID,
                                 UI_SCALE_CONTROL_ID,
                                 FRAMERATE_CONTROL_ID,
                                 AA_CONTROL_ID,
                                 BORDERLESS_CONTROL_ID,
                                 1,
                                 3};
    CHECK(graphics_cycle(nav_items, 12, 3, 40, from_apply_down, 7));
    CHECK(graphics_cycle(nav_items, 12, 3, 39, from_apply_up, 7));
    CHECK(ui_item_id(borderless_bar) == DISPLAY_LEFT_ID &&
          ui_item_id(borderless_knob) == DISPLAY_RIGHT_ID);
    ((RrUiMenu *)gm)->focus_id = FRAMERATE_CONTROL_ID;
    aa_graphics_input_state(gm);
    CHECK(ui_item_shortcut(framerate_label) == 0);
    CHECK(ui_item_shortcut(framerate_left) == 256 && ui_item_shortcut(framerate_right) == 512);
    CHECK(ui_item_width(framerate_label) == 520 && ui_item_height(framerate_label) == 80);
    ((RrUiMenu *)gm)->focus_id = BORDERLESS_CONTROL_ID;
    aa_graphics_input_state(gm);
    CHECK(ui_item_shortcut(borderless_label) == 0);
    CHECK(ui_item_shortcut(borderless_bar) == 256 && ui_item_shortcut(borderless_knob) == 512);

    BYTE overlay_fixture[64] = {0};
    void *overlay_value = overlay_fixture;
    overlay_manager = &overlay_value;
    ((void **)overlay_fixture)[11] = gm;
    aa_graphics_input_state(gm);
    graphics_layout(gm);
    CHECK(!ui_item_input_mask(borderless_label) && !ui_item_input_mask(aa_label));
    CHECK(!ui_item_input_mask(framerate_label) && !ui_item_input_mask(framerate_left));
    CHECK(!ui_item_input_mask(graphics_test_items[4]));
    ((void **)overlay_fixture)[11] = NULL;
    aa_graphics_input_state(gm);
    graphics_layout(gm);
    CHECK(ui_item_input_mask(borderless_label) && ui_item_input_mask(framerate_label));
    overlay_manager = NULL;

    CHECK(((unsigned *)borderless_bar)[100] == 59 && ((unsigned *)borderless_knob)[100] == 60);
    CHECK(ui_item_y(aa_label) == 285 && ui_item_y(framerate_label) == 365 &&
          ui_item_y(borderless_label) == 205);
    CHECK(!graphics_test_items[0][372] && !graphics_test_items[4][372]);

    display_installed = graphics_bridge_ready = TRUE;
    borderless_pending = FALSE;
    *((BYTE *)gm + 305) = FALSE;
    aa_graphics_input(gm, BORDERLESS_CONTROL_ID);
    CHECK(!borderless_pending && !*((BYTE *)gm + 305));
    CHECK(((int *)borderless_bar)[15] == 100 && ((int *)borderless_knob)[15] == 100);
    CHECK(((int *)borderless_bar)[41] == -1 && ((int *)borderless_bar)[42] == -1);
    CHECK(((int *)borderless_knob)[41] == -1 && ((int *)borderless_knob)[42] == -1);
    CHECK(((int *)borderless_label)[41] == -1 && ((int *)borderless_label)[42] == -1);
    aa_graphics_input(gm, DISPLAY_RIGHT_ID);
    CHECK(borderless_pending && !*((BYTE *)gm + 305) && focused == BORDERLESS_CONTROL_ID &&
          ui_menu_focus_id(gm) == BORDERLESS_CONTROL_ID);
    aa_graphics_input(gm, DISPLAY_RIGHT_ID);
    CHECK(!borderless_pending && *((BYTE *)gm + 305));
    aa_graphics_input(gm, DISPLAY_RIGHT_ID);
    CHECK(!borderless_pending && !*((BYTE *)gm + 305));
    aa_graphics_input(gm, DISPLAY_LEFT_ID);
    CHECK(!borderless_pending && *((BYTE *)gm + 305) && focused == BORDERLESS_CONTROL_ID &&
          ui_menu_focus_id(gm) == BORDERLESS_CONTROL_ID);
    aa_graphics_input(gm, DISPLAY_LEFT_ID);
    CHECK(borderless_pending && !*((BYTE *)gm + 305));
    aa_graphics_input(gm, DISPLAY_LEFT_ID);
    CHECK(!borderless_pending && !*((BYTE *)gm + 305));

    delegated = -1;
    aa_graphics_input(gm, 1);
    CHECK(delegated == 1 && focused == RESOLUTION_FOCUS_ID &&
          ui_menu_focus_id(gm) == RESOLUTION_FOCUS_ID);
    delegated = -1;
    aa_graphics_input(gm, 2);
    CHECK(delegated == 2 && focused == RESOLUTION_FOCUS_ID &&
          ui_menu_focus_id(gm) == RESOLUTION_FOCUS_ID);
    display_installed = graphics_bridge_ready = FALSE;

    int saved_visible = graphics_visible;
    graphics_visible = 2;
    graphics_scroll_to(gm, 1, FALSE);
    CHECK(!graphics_test_items[5][372]);
    graphics_scroll_to(gm, 0, FALSE);
    CHECK(graphics_test_items[5][372]);
    graphics_visible = saved_visible;
    graphics_layout(gm);

    static const float apply_focus_colour[4] = {0, 1, 1, 1};
    graphics_focus_colour = apply_focus_colour;
    colour_watch = graphics_test_items[6];
    ((RrUiMenu *)gm)->focus_id = 3;
    aa_graphics_tick(gm);
    CHECK(!memcmp(watched_colour, apply_focus_colour, sizeof(watched_colour)));
    CHECK(ui_item_input_mask(graphics_test_items[6]) == ui_screen_input_mask(screen));
    ((RrUiMenu *)gm)->focus_id = RESOLUTION_FOCUS_ID;
    aa_graphics_tick(gm);
    CHECK(watched_colour[0] == 1 && watched_colour[1] == 1);
    colour_watch = resolution_text;
    aa_graphics_tick(gm);
    CHECK(!memcmp(watched_colour, apply_focus_colour, sizeof(watched_colour)));
    ((RrUiMenu *)gm)->focus_id = 3;
    aa_graphics_tick(gm);
    CHECK(watched_colour[0] == 1 && watched_colour[1] == 1 && watched_colour[2] == 1);
    CHECK(!ui_item_shortcut(graphics_test_items[2]) && !ui_item_shortcut(graphics_test_items[3]));
    colour_watch = graphics_test_items[6];
    aa_graphics_tick(gm);
    CHECK(!memcmp(watched_colour, apply_focus_colour, sizeof(watched_colour)));

    aa_graphics_input(gm, AA_CONTROL_ID);
    CHECK(aa_pending && !aa_requested && ((unsigned *)aa_knob)[100] == 74);
    CHECK(ui_item_width(aa_label) == 820 && ui_item_height(aa_label) == 80);
    CHECK(thumb_colours == 0);
    const float toggle_focus[4] = {0, 1, 1, 0.8f}, toggle_normal[4] = {1, 1, 1, 0.9f};
    aa_graphics_colour(gm, AA_CONTROL_ID, toggle_focus);
    aa_graphics_colour(gm, AA_CONTROL_ID, toggle_normal);
    CHECK(thumb_colours == 0);
    float native_thumb_x = ui_item_x(aa_knob);
    graphics_layout(gm);
    CHECK(ui_item_x(aa_knob) == native_thumb_x);

    const float thumb_scales[] = {0.25f, 0.5f, 1.0f, 1.5f, 2.0f};
    int thumb_visible = graphics_visible;
    for (unsigned si = 0; si < sizeof(thumb_scales) / sizeof(thumb_scales[0]); si++) {
        ((float *)gm)[15] = thumb_scales[si];
        for (int flip = 0; flip < 4; flip++) {
            aa_graphics_input(gm, AA_CONTROL_ID);
            aa_sync_art(gm);
            float expected_x = ui_item_x(aa_knob);
            graphics_visible = 2;
            graphics_scroll_to(gm, 1, FALSE);
            CHECK(ui_item_x(aa_knob) == expected_x && ui_item_y(aa_knob) == ui_item_y(aa_bar));
            CHECK(((unsigned *)aa_knob)[100] == (aa_pending ? 74u : 75u));
            CHECK(((unsigned *)aa_knob)[101] == (aa_pending ? 5u : 3u));
            graphics_scroll_to(gm, 2, FALSE);
            graphics_scroll_to(gm, 0, FALSE);
            CHECK(ui_item_x(aa_knob) == expected_x && ui_item_y(aa_knob) == ui_item_y(aa_bar));
        }
    }
    ((float *)gm)[15] = 0.5f;
    graphics_visible = thumb_visible;
    aa_sync_art(gm);
    graphics_layout(gm);
    aa_graphics_input(gm, 3);
    CHECK(aa_requested && aa_attach_calls == 1 && delegated == 3);
    WCHAR value[32];
    GetPrivateProfileStringW(L"graphics", L"antialiasing", L"", value, 32, config_path);
    CHECK(!wcscmp(value, L"true"));

    aa_graphics_input(gm, FRAMERATE_CONTROL_ID);
    CHECK(framerate_pending == RR_FPS_VSYNC);
    CHECK(framerate_step(90, 1) == 120 && framerate_step(90, -1) == 60);
    const int expected_right[] = {60, 120, 144, 240, RR_FPS_UNLOCKED, RR_FPS_VSYNC};
    for (int i = 0; i < 6; i++) {
        aa_graphics_input(gm, FRAMERATE_RIGHT_ID);
        CHECK(framerate_pending == expected_right[i] && focused == FRAMERATE_CONTROL_ID &&
              ui_menu_focus_id(gm) == FRAMERATE_CONTROL_ID);
    }
    aa_graphics_input(gm, FRAMERATE_LEFT_ID);
    CHECK(framerate_pending == RR_FPS_UNLOCKED && focused == FRAMERATE_CONTROL_ID &&
          ui_menu_focus_id(gm) == FRAMERATE_CONTROL_ID);
    aa_graphics_input(gm, FRAMERATE_RIGHT_ID);
    aa_graphics_input(gm, FRAMERATE_RIGHT_ID);
    aa_graphics_input(gm, FRAMERATE_RIGHT_ID);
    CHECK(framerate_pending == 120 && graphics_dirty(gm));
    colour_watch = framerate_label;
    aa_graphics_colour(gm, FRAMERATE_CONTROL_ID, toggle_focus);
    CHECK(!memcmp(watched_colour, toggle_focus, sizeof(watched_colour)));
    aa_graphics_colour(gm, FRAMERATE_CONTROL_ID, toggle_normal);
    aa_graphics_input(gm, 3);
    CHECK(!vsync_enabled && vsync_get_framerate_limit() == 120);
    GetPrivateProfileStringW(L"graphics", L"framerate_limit", L"", value, 32, config_path);
    CHECK(!wcscmp(value, L"120"));
    GetPrivateProfileStringW(L"graphics", L"vsync", L"missing", value, 32, config_path);
    CHECK(!wcscmp(value, L"missing"));
    aa_graphics_input(gm, FRAMERATE_LEFT_ID);
    aa_graphics_input(gm, FRAMERATE_LEFT_ID);
    CHECK(framerate_pending == RR_FPS_VSYNC);
    aa_graphics_input(gm, 3);
    CHECK(vsync_enabled && vsync_get_framerate_limit() == RR_FPS_VSYNC);
    GetPrivateProfileStringW(L"graphics", L"framerate_limit", L"", value, 32, config_path);
    CHECK(!wcscmp(value, L"vsync"));

    aa_graphics_input(gm, AA_CONTROL_ID);
    CHECK(!aa_pending && aa_requested);
    ((RrUiMenu *)gm)->focus_id = UI_SCALE_CONTROL_ID;
    aa_graphics_input_state(gm);
    CHECK(ui_item_shortcut(ui_slider_label) == 0);
    CHECK(ui_item_shortcut(graphics_test_items[2]) == 0 &&
          ui_item_shortcut(graphics_test_items[3]) == 0);
    CHECK(((int *)ui_slider_label)[41] == -1 && ((int *)ui_slider_label)[42] == -1);
    ((RrUiMenu *)gm)->focus_id = AA_CONTROL_ID;
    aa_graphics_tick(gm);
    CHECK(ui_item_shortcut(aa_label) == 768 && ui_item_shortcut(graphics_test_items[2]) == 0);
    ((RrUiMenu *)gm)->focus_id = RESOLUTION_FOCUS_ID;
    aa_graphics_tick(gm);
    CHECK(((int *)gm)[77] == 0 && ui_item_shortcut(aa_label) == 0);
    CHECK(ui_item_shortcut(graphics_test_items[2]) == 256 &&
          ui_item_shortcut(graphics_test_items[3]) == 512);
    CHECK(ui_item_input_mask(resolution_hover) == 1);
    delegated = -1;
    aa_graphics_input(gm, RESOLUTION_FOCUS_ID);
    CHECK(delegated == -1);
    CHECK(!ui_item_input_mask(aa_bar) && !ui_item_input_mask(aa_knob));
    aa_graphics_input(gm, 3);
    CHECK(!aa_requested);
    aa_graphics_cleanup(gm, NULL, NULL);
    CHECK(cleaned == 1 && !aa_label && !aa_bar && !aa_knob && !framerate_label &&
          !framerate_left && !framerate_right && !resolution_hover && !borderless_label &&
          removed == 19);
    CHECK(!(ui_item_flags(graphics_test_items[6]) & 2));
    CHECK(((int *)graphics_test_items[0])[38] == 1 && ((int *)graphics_test_items[0])[40] == 1);
    CHECK(((int *)graphics_test_items[6])[38] == 0 && ((int *)graphics_test_items[6])[39] == -1);
    CHECK(((int *)graphics_test_items[6])[40] == -1);
    for (int i = 2; i < 4; i++)
        CHECK(((int *)graphics_test_items[i])[38] == 1 &&
              ((int *)graphics_test_items[i])[39] == 4 && ((int *)graphics_test_items[i])[40] == 4);

    testing_graphics_reel = TRUE;
    ((float *)graphics_test_items[0])[9] = 580;
    ((float *)graphics_test_items[1])[9] = 580;
    ((float *)graphics_test_items[2])[9] = ((float *)graphics_test_items[3])[9] = 500;
    ((float *)graphics_test_items[4])[9] = 580;
    UiCanvas short_canvas = {1920, 300};
    ui_scope_tls = TlsAlloc();
    CHECK(ui_scope_tls != TLS_OUT_OF_INDEXES);
    ui_scope_set(&short_canvas);
    aa_graphics_init(gm, NULL, NULL);
    CHECK(graphics_reel && graphics_visible == 2 && graphics_first == 0);
    CHECK(!ui_item_visible(aa_label) && !ui_item_visible(ui_slider_label));
    graphics_scroll_to(gm, 2, FALSE);
    CHECK(graphics_first == 2 && ui_item_visible(framerate_label) &&
          ui_item_visible(framerate_left) && ui_item_visible(framerate_right));
    CHECK(ui_item_input_mask(framerate_left) == ui_screen_input_mask(screen) &&
          ui_item_input_mask(framerate_right) == ui_screen_input_mask(screen));
    CHECK(!ui_item_visible(ui_slider_label));
    CHECK(!ui_item_visible(graphics_test_items[2]));
    graphics_scroll_to(gm, 4, FALSE);
    CHECK(graphics_first == 4 && ui_item_visible(recent_limit_label) &&
          ui_item_visible(recent_limit_restart));
    CHECK(!ui_item_visible(aa_label) && !ui_item_visible(framerate_label) &&
          !ui_item_visible(framerate_left) && !ui_item_visible(framerate_right));
    graphics_scroll_to(gm, 0, FALSE);
    CHECK(ui_item_visible(graphics_test_items[2]) && !ui_item_visible(ui_slider_label));
    CHECK(!ui_item_visible(recent_limit_restart));

    overlay_value = overlay_fixture;
    overlay_manager = &overlay_value;
    ((void **)overlay_fixture)[11] = gm;
    int overlay_first = graphics_first, overlay_reel_ticks = ticks;
    aa_graphics_tick(gm);
    CHECK(ticked > 0 && !ui_item_visible(ui_slider_label));
    CHECK(!ui_item_visible(ui_slider_rail) && !ui_item_visible(ui_slider_knob));
    CHECK(!ui_item_input_mask(aa_label) && !ui_item_input_mask(graphics_test_items[6]));
    CHECK(graphics_first == overlay_first && ticks == overlay_reel_ticks);
    ((void **)overlay_fixture)[11] = NULL;
    overlay_manager = NULL;
    aa_graphics_cleanup(gm, NULL, NULL);
    CHECK(!graphics_reel && constructed == destroyed);

    /* elUIScreen::tick press/hold/release state-machine simulation for all Graphics rows:
     * ensures arrow shortcut press+release never drops row focus or loses masks. */
    testing_graphics_reel = FALSE;
    ui_scope_set(NULL);
    for (int i = 0; i < 7; i++) {
        ZeroMemory(graphics_test_items[i], 1024);
        *(void ***)graphics_test_items[i] = item_vtable;
        ui_item_set_size(graphics_test_items[i], 300, 64);
        graphics_test_items[i][372] = (i == 2 || i == 3) ? 7 : 1;
        ui_item_set_confirm_mask(graphics_test_items[i], (i == 2 || i == 3) ? 0 : 1);
        for (int field = 39; field <= 42; field++)
            ((int *)graphics_test_items[i])[field] = -1;
    }
    ((float *)graphics_test_items[0])[8] = 1370;
    ((float *)graphics_test_items[0])[9] = 580;
    ((float *)graphics_test_items[2])[9] = 500;
    ((float *)graphics_test_items[3])[9] = 500;
    ((float *)graphics_test_items[2])[8] = 550;
    ((float *)graphics_test_items[3])[8] = 1370;
    ((float *)graphics_test_items[4])[8] = 550;
    ((float *)graphics_test_items[4])[9] = 580;
    ((float *)graphics_test_items[5])[9] = 500;
    ui_item_set_id(graphics_test_items[0], 4);
    ui_item_set_id(graphics_test_items[6], 3);
    ui_item_set_id(graphics_test_items[2], 1);
    ui_item_set_id(graphics_test_items[3], 2);
    ui_item_set_vertical_nav(graphics_test_items[0], 1, 1);
    ui_item_set_vertical_nav(graphics_test_items[2], 4, 4);
    ui_item_set_vertical_nav(graphics_test_items[3], 4, 4);
    sim_item_count = 0;
    sim_items[sim_item_count++] = graphics_test_items[2];
    sim_items[sim_item_count++] = graphics_test_items[3];
    sim_items[sim_item_count++] = graphics_test_items[6];
    sim_active = TRUE;
    set_focus = sim_set_focus;
    aa_graphics_init(gm, NULL, NULL);

    /* 1. Framerate selector: press Right -> hold -> release preserves focus & steps presets. */
    ui_menu_keep_focus(gm, FRAMERATE_CONTROL_ID);
    aa_graphics_tick(gm);
    CHECK(sim_get_focus_id() == FRAMERATE_CONTROL_ID && framerate_pending == RR_FPS_VSYNC);
    sim_screen_tick(gm, 512, 512);
    CHECK(framerate_pending == 60);
    sim_screen_tick(gm, 512, 0);
    sim_screen_tick(gm, 0, 0);
    CHECK(sim_get_focus_id() == FRAMERATE_CONTROL_ID &&
          ui_menu_focus_id(gm) == FRAMERATE_CONTROL_ID && ui_item_shortcut(framerate_right) == 512);
    sim_screen_tick(gm, 512, 512);
    sim_screen_tick(gm, 0, 0);
    CHECK(framerate_pending == 120 && sim_get_focus_id() == FRAMERATE_CONTROL_ID);
    sim_screen_tick(gm, 256, 256);
    sim_screen_tick(gm, 0, 0);
    CHECK(framerate_pending == 60 && sim_get_focus_id() == FRAMERATE_CONTROL_ID);
    sim_screen_tick(gm, 1, 1);
    sim_screen_tick(gm, 0, 0);
    CHECK(sim_get_focus_id() == FRAMERATE_CONTROL_ID && framerate_pending == 60);

    /* 2. Fullscreen selector: Right/Left + release and Confirm + release keep focus. */
    display_installed = graphics_bridge_ready = TRUE;
    ui_menu_keep_focus(gm, BORDERLESS_CONTROL_ID);
    aa_graphics_tick(gm);
    sim_screen_tick(gm, 512, 512);
    sim_screen_tick(gm, 0, 0);
    CHECK(borderless_pending && sim_get_focus_id() == BORDERLESS_CONTROL_ID);
    sim_screen_tick(gm, 512, 512);
    sim_screen_tick(gm, 0, 0);
    CHECK(!borderless_pending && *((BYTE *)gm + 305) &&
          sim_get_focus_id() == BORDERLESS_CONTROL_ID);
    sim_screen_tick(gm, 256, 256);
    sim_screen_tick(gm, 0, 0);
    CHECK(borderless_pending && sim_get_focus_id() == BORDERLESS_CONTROL_ID);
    sim_screen_tick(gm, 1, 1);
    sim_screen_tick(gm, 0, 0);
    CHECK(sim_get_focus_id() == BORDERLESS_CONTROL_ID);
    display_installed = graphics_bridge_ready = FALSE;

    /* 3. Recent Tracks selector: Right/Left + release and Confirm + release keep focus. */
    ui_menu_keep_focus(gm, RECENT_LIMIT_ID);
    aa_graphics_tick(gm);
    sim_screen_tick(gm, 512, 512);
    sim_screen_tick(gm, 0, 0);
    CHECK(recent_limit_pending == 20 && sim_get_focus_id() == RECENT_LIMIT_ID);
    sim_screen_tick(gm, 256, 256);
    sim_screen_tick(gm, 0, 0);
    CHECK(recent_limit_pending == 0 && sim_get_focus_id() == RECENT_LIMIT_ID);
    sim_screen_tick(gm, 1, 1);
    sim_screen_tick(gm, 0, 0);
    CHECK(sim_get_focus_id() == RECENT_LIMIT_ID);

    /* 4. Resolution selector: Right/Left + release delegates 2/1 and focuses RESOLUTION_FOCUS_ID. */
    ui_menu_keep_focus(gm, RESOLUTION_FOCUS_ID);
    aa_graphics_tick(gm);
    delegated = -1;
    sim_screen_tick(gm, 512, 512);
    sim_screen_tick(gm, 0, 0);
    CHECK(delegated == 2 && sim_get_focus_id() == RESOLUTION_FOCUS_ID &&
          ui_item_shortcut(graphics_test_items[3]) == 512);
    delegated = -1;
    sim_screen_tick(gm, 256, 256);
    sim_screen_tick(gm, 0, 0);
    CHECK(delegated == 1 && sim_get_focus_id() == RESOLUTION_FOCUS_ID);
    sim_screen_tick(gm, 1, 1);
    sim_screen_tick(gm, 0, 0);
    CHECK(sim_get_focus_id() == RESOLUTION_FOCUS_ID);

    /* 5. Antialiasing toggle: Right/Confirm press+release toggles and restores focus cleanly. */
    ui_menu_keep_focus(gm, AA_CONTROL_ID);
    aa_graphics_tick(gm);
    BOOL aa_start = aa_pending;
    sim_screen_tick(gm, 512, 512);
    sim_screen_tick(gm, 0, 0);
    CHECK(aa_pending == !aa_start && sim_get_focus_id() == AA_CONTROL_ID &&
          ui_menu_focus_id(gm) == AA_CONTROL_ID);
    sim_screen_tick(gm, 1, 1);
    sim_screen_tick(gm, 0, 0);
    CHECK(aa_pending == aa_start && sim_get_focus_id() == AA_CONTROL_ID &&
          ui_menu_focus_id(gm) == AA_CONTROL_ID);

    aa_graphics_cleanup(gm, NULL, NULL);
    CHECK(sim_item_count == 3);
    set_focus = mock_focus;
    sim_active = FALSE;

    TlsFree(ui_scope_tls);
    ui_scope_tls = TLS_OUT_OF_INDEXES;
    DeleteFileW(config_path);
    DeleteFileW(log_path);
    puts("PASS: graphics selectors, navigation ring, reel overflow, and press/hold/release focus");
    return 0;
}
