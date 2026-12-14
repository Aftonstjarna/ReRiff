#define AA_CONTROL_ID 1601
#define RESOLUTION_FOCUS_ID 1604
#define BORDERLESS_CONTROL_ID 1602
#define DISPLAY_LEFT_ID 1605
#define DISPLAY_RIGHT_ID 1606
#define FRAMERATE_CONTROL_ID 1610
#define FRAMERATE_LEFT_ID 1611
#define FRAMERATE_RIGHT_ID 1612
typedef void *(__thiscall *ButtonSpriteFn)(void *, int, int, DWORD, const float *, int);
static ButtonSpriteFn graphics_button_sprite;
static ScreenFn graphics_init_original, graphics_cleanup_original;
static TickFn graphics_tick_original;
static InputFn graphics_input_original;
static ColourFn graphics_colour_original;
static void *aa_menu_owner, *aa_label, *aa_bar, *aa_knob, *resolution_hover;
static void *framerate_label, *framerate_left, *framerate_right;
static void *borderless_label, *borderless_bar, *borderless_knob;
static const float *graphics_focus_colour;
static BOOL aa_pending, borderless_pending, apply_was_menu_item;
static int framerate_pending, graphics_saved_framerate;
static int graphics_restore_focus_id = -1;
static float aa_hit_width, aa_hit_height;
static struct {
    void *item;
    int links[5];
} aa_navigation[4];
static int graphics_saved_resolution, graphics_saved_scale;
static BOOL graphics_saved_full, graphics_saved_borderless, graphics_saved_aa,
    graphics_exit_after_apply;
static BOOL (*attach_antialiasing)(void) = aa_attach;
static const int framerate_presets[] = {RR_FPS_VSYNC, 60, 120, 144, 240, RR_FPS_UNLOCKED};
#define FRAMERATE_PRESET_COUNT ((int)(sizeof(framerate_presets) / sizeof(framerate_presets[0])))

typedef enum {
    GFX_ROW_RESOLUTION,
    GFX_ROW_SELECTOR,
    GFX_ROW_TOGGLE,
    GFX_ROW_SLIDER
} GraphicsRowKind;

typedef struct {
    void *primary;
    void *left;
    void *right;
    void *extra[2];
} GraphicsRowState;

typedef struct {
    GraphicsRowKind kind;
    int focus_id;
    int left_id;
    int right_id;
    const WCHAR *caption;
    const WCHAR *subtitle;
    void (*init_state)(void *menu);
    void (*create_custom)(void *menu, float x, float right, float y, float gap,
                          GraphicsRowState *st);
    void (*sync_art)(void *menu, GraphicsRowState *st);
    void (*on_step)(void *menu, int dir);
    BOOL (*is_dirty)(void *menu);
    void (*on_discard)(void *menu);
    void (*on_layout)(void *menu, GraphicsRowState *st);
    void (*on_tick)(void *menu, GraphicsRowState *st);
    void (*on_cleanup)(void *menu, GraphicsRowState *st);
    void **alias_primary;
    void **alias_left;
    void **alias_right;
    void **alias_extra0;
    void **alias_extra1;
} GraphicsRowSpec;

static void __thiscall aa_graphics_input(void *menu, int selection);
#include "recent_limit_menu.h"

static int framerate_step(int current, int dir) {
    for (int i = 0; i < FRAMERATE_PRESET_COUNT; i++)
        if (framerate_presets[i] == current)
            return framerate_presets[(i + (dir < 0 ? FRAMERATE_PRESET_COUNT - 1 : 1)) %
                                     FRAMERATE_PRESET_COUNT];
    if (dir > 0) {
        for (int i = 1; i < FRAMERATE_PRESET_COUNT - 1; i++)
            if (framerate_presets[i] > current)
                return framerate_presets[i];
        return RR_FPS_UNLOCKED;
    }
    for (int i = FRAMERATE_PRESET_COUNT - 2; i >= 1; i--)
        if (framerate_presets[i] < current)
            return framerate_presets[i];
    return RR_FPS_VSYNC;
}

static void graphics_position_toggle_knob(void *menu, void *bar, void *knob, BOOL enabled) {
    if (aa_menu_owner != menu || !bar || !knob)
        return;
    /* Original gaGraphicsOptions.setTogglebarVars (0x0600117D): derive
     * the thumb from the current bar, not a cached pre-toggle position. */
    float scale = ((float *)menu)[15], pos[2] = {ui_item_x(bar), ui_item_y(bar)};
    if (!enabled)
        pos[0] -= ui_item_width(bar) * scale;
    pos[0] += (enabled ? -25 : 25) * scale;
    sprite_position(knob, pos);
}
static void aa_position_knob(void *menu) {
    graphics_position_toggle_knob(menu, aa_bar, aa_knob, aa_pending);
}

/* Row callbacks for declarative Graphics rows. */
static void resolution_row_init_state(void *menu) {
    graphics_saved_resolution = ((int *)menu)[75];
    graphics_saved_full = *((BYTE *)menu + 305) != 0;
}
static void resolution_row_create(void *menu, float x, float right, float y, float gap,
                                  GraphicsRowState *st) {
    (void)x;
    (void)right;
    (void)y;
    void *left = ((void **)menu)[64], *right_arrow = ((void **)menu)[65];
    float hit_pos[2] = {(ui_item_x(left) + ui_item_x(right_arrow)) * 0.5f, ui_item_y(left)};
    float hit_size[2] = {ui_item_x(right_arrow) - ui_item_x(left) -
                             ui_item_width(left) * ((float *)menu)[14] * 2,
                         gap * 0.7f};
    if (hit_size[0] > 0)
        st->primary = create_blank_button(*ui_instance, RESOLUTION_FOCUS_ID, 0, hit_pos, hit_size);
    if (st->primary) {
        sprite_origin(st->primary, 4);
        ui_item_set_confirm_mask(st->primary, 0);
        ui_item_add_to_screen(ui_menu_screen(menu), st->primary);
    }
}
static BOOL resolution_row_is_dirty(void *menu) {
    return ((int *)menu)[75] != graphics_saved_resolution ||
           (*((BYTE *)menu + 305) != 0) != graphics_saved_full;
}

static void borderless_row_init_state(void *menu) {
    (void)menu;
    borderless_pending = graphics_saved_borderless = borderless_active;
}
static void borderless_row_sync_art(void *menu, GraphicsRowState *st) {
    if (!st->primary)
        return;
    raw_text(st->primary, borderless_pending      ? L"FULLSCREEN: BORDERLESS"
                          : *((BYTE *)menu + 305) ? L"FULLSCREEN: EXCLUSIVE"
                                                  : L"FULLSCREEN: OFF (WINDOWED)");
    float inner = resolution_hover ? ui_item_width(resolution_hover) : aa_hit_width;
    ui_item_set_size(st->primary, inner, aa_hit_height);
}
static void borderless_row_step(void *menu, int dir) {
    int mode = borderless_pending ? 1 : *((BYTE *)menu + 305) ? 2 : 0;
    mode = (mode + (dir < 0 ? 2 : 1)) % 3;
    if (mode == 1 && (!display_installed || !graphics_bridge_ready)) {
        log_line("Borderless requires the matching client helper.");
        return;
    }
    BOOL exclusive = mode == 2;
    if (exclusive != (*((BYTE *)menu + 305) != 0))
        graphics_input_original(menu, 4);
    borderless_pending = mode == 1;
    char trace[128];
    snprintf(trace, sizeof(trace), "Fullscreen selector: mode=%d exclusive=%u.", mode,
             *((BYTE *)menu + 305));
    log_line(trace);
}
static BOOL borderless_row_is_dirty(void *menu) {
    (void)menu;
    return borderless_pending != graphics_saved_borderless;
}
static void borderless_row_discard(void *menu) {
    (void)menu;
    borderless_pending = graphics_saved_borderless;
}

static void aa_row_init_state(void *menu) {
    (void)menu;
    aa_pending = graphics_saved_aa = InterlockedCompareExchange(&aa_requested, 0, 0) != 0;
}
static void aa_row_sync_art(void *menu, GraphicsRowState *st) {
    if (!st->primary)
        return;
    raw_text(st->primary, InterlockedCompareExchange(&aa_fault, 0, 0) ? L"ANTIALIASING UNAVAILABLE"
                                                                      : L"ANTIALIASING");
    ui_item_set_size(st->primary, aa_hit_width, aa_hit_height);
    move_item(st->primary, ui_item_x(st->primary), ui_item_y(st->primary));
    if (st->left && st->right) {
        sprite_def(st->right, aa_pending ? 74 : 75);
        sprite_origin(st->right, aa_pending ? 5 : 3);
        aa_position_knob(menu);
    }
}
static void aa_row_step(void *menu, int dir) {
    (void)menu;
    (void)dir;
    aa_pending = !aa_pending;
    InterlockedExchange(&aa_fault, 0);
}
static BOOL aa_row_is_dirty(void *menu) {
    (void)menu;
    return aa_pending != graphics_saved_aa;
}
static void aa_row_discard(void *menu) {
    (void)menu;
    aa_pending = graphics_saved_aa;
}
static void aa_row_layout(void *menu, GraphicsRowState *st) {
    (void)st;
    aa_position_knob(menu);
}

static void framerate_row_init_state(void *menu) {
    (void)menu;
    framerate_pending = graphics_saved_framerate = vsync_get_framerate_limit();
}
static void framerate_row_sync_art(void *menu, GraphicsRowState *st) {
    (void)menu;
    if (!st->primary)
        return;
    WCHAR text[64];
    if (framerate_pending < 0)
        wcscpy(text, L"FRAMERATE: REFRESH RATE");
    else if (framerate_pending == 0)
        wcscpy(text, L"FRAMERATE: UNLOCKED");
    else
        _snwprintf(text, 64, L"FRAMERATE: %d FPS", framerate_pending);
    raw_text(st->primary, text);
    float inner = resolution_hover ? ui_item_width(resolution_hover) : aa_hit_width;
    ui_item_set_size(st->primary, inner, aa_hit_height);
}
static void framerate_row_step(void *menu, int dir) {
    (void)menu;
    framerate_pending = framerate_step(framerate_pending, dir);
}
static BOOL framerate_row_is_dirty(void *menu) {
    (void)menu;
    return framerate_pending != graphics_saved_framerate;
}
static void framerate_row_discard(void *menu) {
    (void)menu;
    framerate_pending = graphics_saved_framerate;
}

static void ui_scale_row_init_state(void *menu) {
    (void)menu;
    ui_slider_pending = graphics_saved_scale = ui_scale_value;
}
static void ui_scale_row_create(void *menu, float x, float right, float y, float gap,
                                GraphicsRowState *st) {
    ui_slider_create(menu, x, y, right, gap);
    st->primary = ui_slider_label;
    st->left = ui_slider_rail;
    st->right = ui_slider_knob;
    st->extra[0] = ui_slider_min;
    st->extra[1] = ui_slider_max;
}
static BOOL ui_scale_row_is_dirty(void *menu) {
    (void)menu;
    return ui_slider_pending != graphics_saved_scale;
}
static void ui_scale_row_discard(void *menu) {
    (void)menu;
    ui_slider_pending = graphics_saved_scale;
}
static void ui_scale_row_layout(void *menu, GraphicsRowState *st) {
    (void)menu;
    (void)st;
    if (ui_slider_rail)
        ui_slider_y = ui_item_y(ui_slider_rail);
    ui_slider_art();
}
static void ui_scale_row_tick(void *menu, GraphicsRowState *st) {
    (void)st;
    ui_slider_tick(menu);
}
static void ui_scale_row_cleanup(void *menu, GraphicsRowState *st) {
    (void)menu;
    (void)st;
    ui_slider_dragging = FALSE;
}

static void recent_limit_row_sync_art(void *menu, GraphicsRowState *st) {
    (void)menu;
    if (!st->primary)
        return;
    float inner = resolution_hover ? ui_item_width(resolution_hover) : aa_hit_width;
    ui_item_set_size(st->primary, inner, aa_hit_height * 0.7f);
    recent_limit_art();
}

static const GraphicsRowSpec graphics_rows[] = {
    {GFX_ROW_RESOLUTION,
     RESOLUTION_FOCUS_ID,
     1,
     2,
     NULL,
     NULL,
     resolution_row_init_state,
     resolution_row_create,
     NULL,
     NULL,
     resolution_row_is_dirty,
     NULL,
     NULL,
     NULL,
     NULL,
     &resolution_hover,
     NULL,
     NULL,
     NULL,
     NULL},
    {GFX_ROW_SELECTOR,
     BORDERLESS_CONTROL_ID,
     DISPLAY_LEFT_ID,
     DISPLAY_RIGHT_ID,
     NULL,
     NULL,
     borderless_row_init_state,
     NULL,
     borderless_row_sync_art,
     borderless_row_step,
     borderless_row_is_dirty,
     borderless_row_discard,
     NULL,
     NULL,
     NULL,
     &borderless_label,
     &borderless_bar,
     &borderless_knob,
     NULL,
     NULL},
    {GFX_ROW_TOGGLE,
     AA_CONTROL_ID,
     0,
     0,
     L"ANTIALIASING",
     NULL,
     aa_row_init_state,
     NULL,
     aa_row_sync_art,
     aa_row_step,
     aa_row_is_dirty,
     aa_row_discard,
     aa_row_layout,
     NULL,
     NULL,
     &aa_label,
     &aa_bar,
     &aa_knob,
     NULL,
     NULL},
    {GFX_ROW_SELECTOR,
     FRAMERATE_CONTROL_ID,
     FRAMERATE_LEFT_ID,
     FRAMERATE_RIGHT_ID,
     NULL,
     NULL,
     framerate_row_init_state,
     NULL,
     framerate_row_sync_art,
     framerate_row_step,
     framerate_row_is_dirty,
     framerate_row_discard,
     NULL,
     NULL,
     NULL,
     &framerate_label,
     &framerate_left,
     &framerate_right,
     NULL,
     NULL},
    {GFX_ROW_SLIDER,
     UI_SCALE_CONTROL_ID,
     0,
     0,
     NULL,
     NULL,
     ui_scale_row_init_state,
     ui_scale_row_create,
     NULL,
     NULL,
     ui_scale_row_is_dirty,
     ui_scale_row_discard,
     ui_scale_row_layout,
     ui_scale_row_tick,
     ui_scale_row_cleanup,
     &ui_slider_label,
     &ui_slider_rail,
     &ui_slider_knob,
     &ui_slider_min,
     &ui_slider_max},
    {GFX_ROW_SELECTOR,
     RECENT_LIMIT_ID,
     RECENT_LEFT_ID,
     RECENT_RIGHT_ID,
     NULL,
     L"Restart required",
     recent_limit_init_state,
     NULL,
     recent_limit_row_sync_art,
     recent_limit_step,
     recent_limit_is_dirty,
     recent_limit_discard,
     NULL,
     NULL,
     NULL,
     &recent_limit_label,
     &recent_limit_left,
     &recent_limit_right,
     &recent_limit_restart,
     NULL},
};
#define GRAPHICS_ROW_COUNT ((int)(sizeof(graphics_rows) / sizeof(graphics_rows[0])))
static GraphicsRowState graphics_row_states[GRAPHICS_ROW_COUNT];

static BOOL graphics_row_matches(const GraphicsRowSpec *spec, int id) {
    if (id == spec->focus_id)
        return TRUE;
    if (spec->kind == GFX_ROW_RESOLUTION || spec->kind == GFX_ROW_SELECTOR)
        return id == spec->left_id || id == spec->right_id;
    return FALSE;
}
static int graphics_row_for_id(int id) {
    for (int r = 0; r < GRAPHICS_ROW_COUNT; r++)
        if (graphics_row_matches(&graphics_rows[r], id))
            return r;
    return -1;
}
static int graphics_nav_id(void *menu, int row) {
    if (row == 0)
        return ui_item_id(((void **)menu)[64]);
    return graphics_rows[row].focus_id;
}
static void graphics_sync_row_aliases(const GraphicsRowSpec *spec, const GraphicsRowState *st) {
    if (spec->alias_primary)
        *spec->alias_primary = st->primary;
    if (spec->alias_left)
        *spec->alias_left = st->left;
    if (spec->alias_right)
        *spec->alias_right = st->right;
    if (spec->alias_extra0)
        *spec->alias_extra0 = st->extra[0];
    if (spec->alias_extra1)
        *spec->alias_extra1 = st->extra[1];
}
static BOOL graphics_dirty(void *menu) {
    for (int r = 0; r < GRAPHICS_ROW_COUNT; r++)
        if (graphics_rows[r].is_dirty && graphics_rows[r].is_dirty(menu))
            return TRUE;
    return FALSE;
}
static void graphics_save_prompt_result(void *menu, int choice) {
    if (choice < 0)
        return;
    if (choice) {
        graphics_exit_after_apply = TRUE;
        aa_graphics_input(menu, 3);
    } else {
        for (int r = 0; r < GRAPHICS_ROW_COUNT; r++)
            if (graphics_rows[r].on_discard)
                graphics_rows[r].on_discard(menu);
        graphics_input_original(menu, 2000);
    }
}

#include "graphics_scroll.h"

static void aa_connect_navigation(void *menu) {
    void *full = ((void **)menu)[62], *apply = ((void **)menu)[66];
    void *left = ((void **)menu)[64], *right = ((void **)menu)[65];
    void *items[4] = {full, apply, left, right};
    for (int i = 0; i < 4; i++) {
        aa_navigation[i].item = items[i];
        memcpy(aa_navigation[i].links, ui_item_nav_ptr(items[i]), sizeof(aa_navigation[i].links));
    }
    int apply_id = ui_item_id(apply);
    /* Native direction handler 0x44AA60: mode 1 uses IDs at +9C/+A0 for
     * Up/Down. Wire every table row into a closed Up/Down ring with Apply. */
    for (int r = 0; r < GRAPHICS_ROW_COUNT; r++) {
        const GraphicsRowSpec *spec = &graphics_rows[r];
        GraphicsRowState *st = &graphics_row_states[r];
        int up_id = (r == 0) ? apply_id : graphics_nav_id(menu, r - 1);
        int down_id = (r == GRAPHICS_ROW_COUNT - 1) ? apply_id : graphics_nav_id(menu, r + 1);
        if (spec->kind == GFX_ROW_RESOLUTION) {
            for (int i = 2; i < 4; i++) {
                ((int *)items[i])[38] = 1;
                ((int *)items[i])[39] = up_id;
                ((int *)items[i])[40] = down_id;
            }
            ((int *)full)[38] = 1;
            ((int *)full)[40] = down_id;
            if (st->primary)
                ui_item_set_vertical_nav(st->primary, up_id, down_id);
        } else if (spec->kind == GFX_ROW_SELECTOR) {
            if (st->primary)
                ui_item_set_vertical_nav(st->primary, up_id, down_id);
            if (st->left)
                ui_item_set_vertical_nav(st->left, up_id, down_id);
            if (st->right)
                ui_item_set_vertical_nav(st->right, up_id, down_id);
        } else {
            if (st->primary)
                ui_item_set_vertical_nav(st->primary, up_id, down_id);
        }
    }
    /* Vanilla init clears the Apply button's menu-item bit (+372, bit 1).
     * Opt the existing sprite into the native focus/highlight lifecycle. */
    apply_was_menu_item = (ui_item_flags(apply) & 2) != 0;
    menu_item(apply, TRUE);
    ((int *)apply)[38] = 1;
    ((int *)apply)[39] = graphics_nav_id(menu, GRAPHICS_ROW_COUNT - 1);
    ((int *)apply)[40] = graphics_nav_id(menu, 0);
}
static void aa_load_preference(void) {
    WCHAR value[16];
    GetPrivateProfileStringW(L"graphics", L"antialiasing", L"false", value, 16, config_path);
    InterlockedExchange(&aa_requested, !_wcsicmp(value, L"true") || !wcscmp(value, L"1") ||
                                           !_wcsicmp(value, L"yes"));
}
static void aa_sync_art(void *menu) {
    if (aa_menu_owner != menu)
        return;
    for (int r = 0; r < GRAPHICS_ROW_COUNT; r++)
        if (graphics_rows[r].sync_art)
            graphics_rows[r].sync_art(menu, &graphics_row_states[r]);
}
static void aa_graphics_input_state(void *menu) {
    if (aa_menu_owner != menu || !aa_label)
        return;
    DWORD mask = ui_menu_screen_mask(menu);
    int focus = ui_menu_focus_id(menu);
    int active_row = graphics_row_for_id(focus);
    for (int r = 0; r < GRAPHICS_ROW_COUNT; r++) {
        const GraphicsRowSpec *spec = &graphics_rows[r];
        GraphicsRowState *st = &graphics_row_states[r];
        BOOL row_focused = (active_row == r);
        if (spec->kind == GFX_ROW_RESOLUTION) {
            row_visible(st->primary, TRUE, mask);
        } else if (spec->kind == GFX_ROW_SELECTOR) {
            row_visible(st->primary, TRUE, mask);
            row_visible(st->left, TRUE, mask);
            row_visible(st->right, TRUE, mask);
            /* Arrows alone own Left/Right; center label has shortcut=0 so one
             * press advances once without also activating the label. */
            if (st->primary)
                ui_item_set_shortcut(st->primary, 0);
            if (st->left)
                ui_item_set_shortcut(st->left, row_focused ? 256 : 0);
            if (st->right)
                ui_item_set_shortcut(st->right, row_focused ? 512 : 0);
        } else if (spec->kind == GFX_ROW_TOGGLE) {
            row_visible(st->primary, TRUE, mask);
            row_visible(st->left, TRUE, 0);
            row_visible(st->right, TRUE, 0);
            if (st->primary)
                ui_item_set_shortcut(st->primary, row_focused ? 768 : 0);
        } else if (spec->kind == GFX_ROW_SLIDER) {
            row_visible(st->primary, TRUE, mask);
            row_visible(st->left, TRUE, 0);
            row_visible(st->right, TRUE, 0);
            /* Slider polls Left/Right directly; no button shortcut on label. */
            if (st->primary)
                ui_item_set_shortcut(st->primary, 0);
        }
    }
    /* Apply was not part of vanilla row input. Keep its native mask aligned
     * with the active screen, just like the selectable settings rows. */
    row_visible(((void **)menu)[66], TRUE, mask);
    if (focus == 3 || active_row > 0)
        for (int i = 62; i <= 65; i++)
            if (((void **)menu)[i])
                ui_item_set_shortcut(((void **)menu)[i], 0);
    if (active_row == 0) {
        if (focus == RESOLUTION_FOCUS_ID)
            ((int *)menu)[77] = 0;
        ui_item_set_shortcut(((void **)menu)[62], 0);
        ui_item_set_shortcut(((void **)menu)[64], 256);
        ui_item_set_shortcut(((void **)menu)[65], 512);
    }
}
static void make_graphics_toggle(void *menu, int id, const WCHAR *caption, float x, float y,
                                 float right, float gap, void **label, void **bar, void **knob) {
    *label = create_text(caption, x, y, 3, 0, 1, -1, FALSE, -1, FALSE, TRUE);
    if (!*label)
        return;
    ui_item_set_id(*label, id);
    ui_item_set_priority(*label, 100);
    menu_item(*label, TRUE);
    ui_item_set_size(*label, right - x, gap);
    static const float normal[4] = {1, 1, 1, 0.9f};
    colour_item(*label, normal);
    ui_item_add_to_screen(ui_menu_screen(menu), *label);
    float pos[2] = {right, y};
    *bar = create_sprite(*ui_instance, 73, pos, 5, -1);
    *knob = create_sprite(*ui_instance, 75, pos, 3, -1);
    void *parts[2] = {*bar, *knob};
    for (int i = 0; i < 2; i++)
        if (parts[i]) {
            void *item = parts[i];
            menu_item(item, FALSE);
            enable_input(item, FALSE);
            ui_item_set_priority(item, 100);
            scale_item(item, ((float *)menu)[14], ((float *)menu)[15]);
            if (!i) {
                colour_item(item, normal);
                ui_item_set_confirm_mask(item, 0);
                ((int *)item)[38] = ((int *)item)[39] = ((int *)item)[40] = 1;
            }
            ui_item_add_to_screen(ui_menu_screen(menu), item);
        }
}
static void make_graphics_selector(void *menu, float x, float right, float y, float gap,
                                   int center_id, int left_id, int right_id, const WCHAR *subtitle,
                                   GraphicsRowState *st) {
    /* Match gaGraphicsOptions.initScreens: original arrow sprites 59/60,
     * createButtonSprite, origins 3/5 and native directional input. */
    void *left = ((void **)menu)[64], *right_arrow = ((void **)menu)[65];
    float label_x =
        subtitle ? (ui_item_x(left) + ui_item_x(right_arrow)) * 0.5f : (x + right) * 0.5f;
    float label_y = subtitle ? y - gap * 0.12f : y;
    st->primary = create_text(L"", label_x, label_y, 3, 1, 1, -1, FALSE, -1, FALSE, TRUE);
    if (st->primary) {
        ui_item_set_id(st->primary, center_id);
        ui_item_set_priority(st->primary, 100);
        ui_item_set_confirm_mask(st->primary, 0);
        menu_item(st->primary, TRUE);
        ui_item_add_to_screen(ui_menu_screen(menu), st->primary);
    }
    for (int i = 0; i < 2; i++) {
        void *source = ((void **)menu)[64 + i];
        float pos[2] = {ui_item_x(source), y};
        void *arrow = graphics_button_sprite(*ui_instance, i ? 60 : 59, i ? right_id : left_id, 0,
                                             pos, i ? 5 : 3);
        if (i)
            st->right = arrow;
        else
            st->left = arrow;
        if (arrow) {
            ui_item_set_priority(arrow, 100);
            ui_item_set_confirm_mask(arrow, 0);
            scale_item(arrow, ((float *)menu)[14], ((float *)menu)[15]);
            ui_item_add_to_screen(ui_menu_screen(menu), arrow);
        }
    }
    if (subtitle) {
        st->extra[0] =
            create_text(subtitle, label_x, y + gap * 0.30f, 3, 1, 0, -1, FALSE, -1, FALSE, TRUE);
        if (st->extra[0]) {
            void *item = st->extra[0];
            float height = ui_item_height(item);
            if (height > 0) {
                float factor = gap * 0.22f / height;
                scale_item(item, factor, factor);
            }
            static const float muted[4] = {1, 1, 1, 0.65f};
            colour_item(item, muted);
            menu_item(item, FALSE);
            enable_input(item, FALSE);
            ui_item_set_priority(item, 100);
            ui_item_add_to_screen(ui_menu_screen(menu), item);
        }
    }
}
static void __thiscall aa_graphics_init(void *menu, void *screen, void *lower) {
    if (display_installed && graphics_bridge_ready) {
        void *pc = display_pc();
        if (pc) {
            prepare_extra_modes(pc);
            display_catalog_scope = TRUE;
        }
    }
    graphics_init_original(menu, screen, lower);
    display_catalog_scope = FALSE;
    aa_menu_owner = menu;
    graphics_restore_focus_id = -1;
    ZeroMemory(graphics_row_states, sizeof(graphics_row_states));
    for (int r = 0; r < GRAPHICS_ROW_COUNT; r++)
        graphics_sync_row_aliases(&graphics_rows[r], &graphics_row_states[r]);
    ZeroMemory(aa_navigation, sizeof(aa_navigation));
    void *full = ((void **)menu)[62], *left = ((void **)menu)[64], *label = ((void **)menu)[73];
    if (!readable(full, 404) || !readable(left, 404) || !readable(((void **)menu)[65], 404) ||
        !readable(label, 484) || !readable(((void **)menu)[66], 404))
        return;
    float gap = ui_item_y(full) - ui_item_y(left);
    if (gap <= 0)
        return;
    /* Vanilla centres two rows in the screen. The extended list starts below
     * the native header band so that unused space above cannot hide rows. */
    float resolution_y = 170 * ((float *)menu)[15] + gap * 0.5f;
    float x = ui_item_x(label), right = ui_item_x(full);
    for (int i = 62; i <= 65; i++)
        if (((void **)menu)[i]) {
            void *item = ((void **)menu)[i];
            move_item(item, ui_item_x(item), i <= 63 ? resolution_y + gap : resolution_y);
        }
    move_item(label, x, resolution_y + gap);
    void **begin = ((void ***)menu)[70], **end = ((void ***)menu)[71];
    if (begin && end && end >= begin && end - begin < 256 &&
        readable(begin, (size_t)(end - begin) * sizeof(void *)))
        for (void **it = begin; it != end; it++)
            if (readable(*it, 484))
                move_item(*it, ui_item_x(*it), resolution_y);
    aa_hit_width = right - x;
    aa_hit_height = gap;
    for (int r = 0; r < GRAPHICS_ROW_COUNT; r++) {
        const GraphicsRowSpec *spec = &graphics_rows[r];
        GraphicsRowState *st = &graphics_row_states[r];
        float row_y = resolution_y + gap * r;
        if (spec->init_state)
            spec->init_state(menu);
        if (spec->create_custom)
            spec->create_custom(menu, x, right, row_y, gap, st);
        else if (spec->kind == GFX_ROW_SELECTOR)
            make_graphics_selector(menu, x, right, row_y, gap, spec->focus_id, spec->left_id,
                                   spec->right_id, spec->subtitle, st);
        else if (spec->kind == GFX_ROW_TOGGLE)
            make_graphics_toggle(menu, spec->focus_id, spec->caption, x, row_y, right, gap,
                                 &st->primary, &st->left, &st->right);
        graphics_sync_row_aliases(spec, st);
    }
    if (!aa_label || !framerate_label || !borderless_label)
        return;
    aa_connect_navigation(menu);
    graphics_exit_after_apply = FALSE;
    aa_sync_art(menu);
    graphics_scroll_init(menu, gap);
    /* Native screen navigation otherwise spends the first direction press
     * acquiring focus. Start on the visible resolution row using the same
     * screen focus and menu bookkeeping used when revealing scrolled rows. */
    ui_menu_keep_focus(menu, ui_item_id(left));
}
static void __thiscall aa_graphics_cleanup(void *menu, void *screen, void *lower) {
    if (aa_menu_owner == menu) {
        graphics_exit_after_apply = FALSE;
        graphics_restore_focus_id = -1;
        graphics_scroll_cleanup();
        menu_item(((void **)menu)[66], apply_was_menu_item);
        for (int i = 0; i < 4; i++)
            if (aa_navigation[i].item) {
                memcpy(ui_item_nav_ptr(aa_navigation[i].item), aa_navigation[i].links,
                       sizeof(aa_navigation[i].links));
                aa_navigation[i].item = NULL;
            }
        void *scr = ui_menu_screen(menu);
        for (int r = 0; r < GRAPHICS_ROW_COUNT; r++) {
            const GraphicsRowSpec *spec = &graphics_rows[r];
            GraphicsRowState *st = &graphics_row_states[r];
            void *parts[5] = {st->primary, st->left, st->right, st->extra[0], st->extra[1]};
            for (int i = 0; i < 5; i++)
                if (parts[i])
                    ui_item_remove_from_screen(scr, parts[i]);
            if (spec->on_cleanup)
                spec->on_cleanup(menu, st);
            ZeroMemory(st, sizeof(*st));
            graphics_sync_row_aliases(spec, st);
        }
        aa_menu_owner = NULL;
    }
    graphics_cleanup_original(menu, screen, lower);
}
static void __thiscall aa_graphics_input_scoped(void *menu, int selection) {
    if (aa_menu_owner == menu && aa_label) {
        if (selection == 2000 && graphics_dirty(menu)) {
            if (!save_prompt_begin(menu, graphics_save_prompt_result))
                log_line("Cannot show native save prompt; Graphics left open.");
            return;
        }
        if (selection == 4)
            return; /* Hidden vanilla switch is driven by selector only. */
        int row = graphics_row_for_id(selection);
        if (row >= 0) {
            const GraphicsRowSpec *spec = &graphics_rows[row];
            GraphicsRowState *st = &graphics_row_states[row];
            if (spec->kind == GFX_ROW_RESOLUTION) {
                if (selection == spec->left_id || selection == spec->right_id) {
                    graphics_input_original(menu, selection);
                    if (st->primary)
                        ui_menu_keep_focus(menu, spec->focus_id);
                }
                return;
            }
            if (spec->kind == GFX_ROW_SELECTOR) {
                if (selection == spec->focus_id)
                    return;
                int dir = (selection == spec->left_id) ? -1 : 1;
                if (spec->on_step)
                    spec->on_step(menu, dir);
                if (spec->sync_art)
                    spec->sync_art(menu, st);
                ui_menu_keep_focus(menu, spec->focus_id);
                return;
            }
            if (spec->kind == GFX_ROW_TOGGLE) {
                if (spec->on_step)
                    spec->on_step(menu, 0);
                if (spec->sync_art)
                    spec->sync_art(menu, st);
                graphics_restore_focus_id = spec->focus_id;
                return;
            }
            if (spec->kind == GFX_ROW_SLIDER)
                return;
        }
        if (selection == 3) {
            if (!recent_limit_save()) {
                graphics_exit_after_apply = FALSE;
                log_line("Could not save Recent Tracks limit; Graphics left open.");
                return;
            }
            ui_slider_save();
            if (aa_pending && !attach_antialiasing()) {
                aa_pending = FALSE;
                aa_fail(
                    "Antialiasing unavailable: original graphics device could not be attached.");
            }
            if (WritePrivateProfileStringW(L"graphics", L"antialiasing",
                                           aa_pending ? L"true" : L"false", config_path))
                InterlockedExchange(&aa_requested, aa_pending);
            else
                log_line("Could not save antialiasing preference.");
            BOOL fps_saved = rr_save_framerate_limit(config_path, framerate_pending);
            if (!fps_saved)
                log_line("Could not save framerate limit.");
            if (aa_pending != (InterlockedCompareExchange(&aa_requested, 0, 0) != 0) ||
                !fps_saved || ui_slider_pending != ui_scale_value) {
                graphics_exit_after_apply = FALSE;
                log_line("Graphics save failed; settings left open.");
                return;
            }
            BOOL vsync_changed =
                (framerate_pending < 0) != (InterlockedCompareExchange(&vsync_enabled, 0, 0) != 0);
            vsync_set_framerate_limit(framerate_pending);
            graphics_saved_aa = aa_pending;
            graphics_saved_framerate = framerate_pending;
            graphics_saved_scale = ui_slider_pending;
            graphics_saved_resolution = ((int *)menu)[75];
            graphics_saved_full = *((BYTE *)menu + 305) != 0;
            graphics_saved_borderless = borderless_pending;
            aa_sync_art(menu);
            if (apply_display(menu, borderless_pending)) {
                if (!display_change.active && (vsync_changed || vsync_needs_reset()))
                    vsync_apply_reset();
                return;
            }
        }
    }
    graphics_input_original(menu, selection);
}
static void __thiscall aa_graphics_input(void *menu, int selection) {
    /* Renderer resets and camera/viewport callbacks always use real dimensions. */
    UiCanvas *previous = ui_scope();
    if (selection == 3)
        ui_scope_set(NULL);
    aa_graphics_input_scoped(menu, selection);
    if (selection == 3)
        ui_scope_set(previous);
}
static void __thiscall aa_graphics_colour(void *menu, int id, const float *colour) {
    graphics_colour_original(menu, id, colour);
    if (menu != aa_menu_owner)
        return;
    int r = graphics_row_for_id(id);
    if (r < 0)
        return;
    const GraphicsRowSpec *spec = &graphics_rows[r];
    GraphicsRowState *st = &graphics_row_states[r];
    static const float normal[4] = {1, 1, 1, 0.9f};
    if (spec->kind == GFX_ROW_SELECTOR) {
        if (st->primary)
            colour_item(st->primary, colour);
        if (st->left)
            colour_item(st->left, normal);
        if (st->right)
            colour_item(st->right, normal);
    } else if (spec->kind == GFX_ROW_TOGGLE) {
        if (st->primary)
            colour_item(st->primary, colour);
        if (st->left)
            colour_item(st->left, colour);
    } else if (spec->kind == GFX_ROW_SLIDER) {
        void *parts[5] = {st->primary, st->left, st->right, st->extra[0], st->extra[1]};
        for (int i = 0; i < 5; i++)
            if (parts[i])
                colour_item(parts[i], colour);
    }
}
static void __thiscall aa_graphics_tick(void *menu) {
    save_prompt_tick(menu);
    if (menu_overlay_active()) {
        ui_slider_dragging = FALSE;
        InterlockedExchange(&graphics_scroll_active, 0);
        aa_graphics_input_state(menu);
        graphics_tick_original(menu);
        /* Input reconciliation exposes added rows. Preserve the existing reel
         * viewport while the native overlay owns input, without ticking it. */
        graphics_layout(menu);
        return;
    }
    if (menu == aa_menu_owner) {
        for (int r = 0; r < GRAPHICS_ROW_COUNT; r++)
            if (graphics_rows[r].on_tick)
                graphics_rows[r].on_tick(menu, &graphics_row_states[r]);
    }
    aa_graphics_input_state(menu);
    graphics_scroll_tick(menu);
    graphics_tick_original(menu);
    if (menu == aa_menu_owner && graphics_restore_focus_id != -1) {
        int focus = ui_menu_focus_id(menu);
        if (focus == -1) {
            ui_menu_keep_focus(menu, graphics_restore_focus_id);
            graphics_restore_focus_id = -1;
        } else if (focus != graphics_restore_focus_id) {
            graphics_restore_focus_id = -1;
        }
    }
    aa_graphics_input_state(menu);
    graphics_layout(menu);
    if (menu == aa_menu_owner) {
        static const float normal[4] = {1, 1, 1, 0.9f};
        for (int r = 0; r < GRAPHICS_ROW_COUNT; r++)
            if (graphics_rows[r].kind == GFX_ROW_SELECTOR) {
                colour_item(graphics_row_states[r].left, normal);
                colour_item(graphics_row_states[r].right, normal);
            }
        colour_item(((void **)menu)[66],
                    ui_menu_focus_id(menu) == 3 ? graphics_focus_colour : normal);
    }
    display_style();
    if (menu == aa_menu_owner && graphics_exit_after_apply && !display_change.active &&
        ((int *)menu)[102] == 0 && readable(overlay_manager, 4) && readable(*overlay_manager, 48) &&
        !((void **)*overlay_manager)[11]) {
        graphics_exit_after_apply = FALSE;
        graphics_input_original(menu, 2000);
        return;
    }
    if (aa_menu_owner == menu && InterlockedCompareExchange(&aa_fault, 0, 0)) {
        aa_pending = FALSE;
        aa_sync_art(menu);
    }
    if (aa_menu_owner == menu && ui_menu_focus_id(menu) == RESOLUTION_FOCUS_ID) {
        void **begin = ((void ***)menu)[70], **end = ((void ***)menu)[71];
        if (begin && end && end >= begin && end - begin < 256 &&
            readable(begin, (size_t)(end - begin) * sizeof(void *)))
            for (void **it = begin; it != end; it++)
                if (readable(*it, 484))
                    colour_item(*it, graphics_focus_colour);
    }
    /* Vanilla's two-row highlight state retains Resolution when Apply or any
     * added row gains focus. Clear that prior highlight cleanly. */
    int focus = ui_menu_focus_id(menu);
    if (aa_menu_owner == menu && (focus == 3 || graphics_row_for_id(focus) > 0)) {
        static const float normal[4] = {1, 1, 1, 0.9f};
        colour_item(((void **)menu)[73], normal);
        void **begin = ((void ***)menu)[70], **end = ((void ***)menu)[71];
        if (begin && end && end >= begin && end - begin < 256 &&
            readable(begin, (size_t)(end - begin) * sizeof(void *)))
            for (void **it = begin; it != end; it++)
                if (readable(*it, 484))
                    colour_item(*it, normal);
    }
}
static BOOL validate_graphics_aa_menu(BYTE *base, uintptr_t address) {
    const DWORD slots[5] = {3, 15, 16, 24, 26},
                entries[5] = {0x2eca10, 0x2eea04, 0x2eda8c, 0x2eccd1, 0x2ec6e9},
                fixups[5] = {0x7a59b4, 0x7a5a30, 0x7a5a2c, 0x7a59b8, 0x7a59a8};
    void **table = (void **)(base + 0x7a59c0);
    if (!readable(table, 27 * sizeof(void *)))
        return FALSE;
    for (int i = 0; i < 5; i++) {
        BYTE *code = base + entries[i];
        if ((uintptr_t)table[slots[i]] != address + entries[i] || !readable(code, 6) ||
            code[0] != 0xff || code[1] != 0x25 ||
            *(DWORD *)(code + 2) != (DWORD)(address + fixups[i]))
            return FALSE;
    }
    return TRUE;
}
static BOOL install_graphics_aa_menu(BYTE *base) {
    if (!validate_graphics_aa_menu(base, (uintptr_t)base))
        return FALSE;
    void **table = (void **)(base + 0x7a59c0);
    DWORD old;
    graphics_button_sprite = (ButtonSpriteFn)(base + 0x222c0);
    graphics_focus_colour = (const float *)(base + 0x7a5644);
    if (!VirtualProtect(table, 27 * sizeof(void *), PAGE_READWRITE, &old))
        return FALSE;
    graphics_tick_original = (TickFn)table[3];
    graphics_init_original = (ScreenFn)table[15];
    graphics_cleanup_original = (ScreenFn)table[16];
    graphics_input_original = (InputFn)table[24];
    graphics_colour_original = (ColourFn)table[26];
    InterlockedExchangePointer(&table[3], (void *)aa_graphics_tick);
    InterlockedExchangePointer(&table[15], (void *)aa_graphics_init);
    InterlockedExchangePointer(&table[16], (void *)aa_graphics_cleanup);
    InterlockedExchangePointer(&table[24], (void *)aa_graphics_input);
    InterlockedExchangePointer(&table[26], (void *)aa_graphics_colour);
    DWORD ignored;
    VirtualProtect(table, 27 * sizeof(void *), old, &ignored);
    aa_load_preference();
    return TRUE;
}
