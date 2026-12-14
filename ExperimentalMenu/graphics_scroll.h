/* Same native file-picker reel and reveal-before-navigation adapter as Settings. */
#define GRAPHICS_MAX_DIRECTIONS 32
static void *graphics_reel;
static int graphics_first, graphics_visible;
static float graphics_gap;
static volatile LONG graphics_scroll_active, graphics_wheel;
static struct {
    void *item;
    float x, y;
    int row;
    BOOL input, mode_label;
    int mode_index;
} graphics_parts[280];
static unsigned graphics_part_count;
static struct {
    void *item;
    void **original;
    void *table[49];
} graphics_directions[GRAPHICS_MAX_DIRECTIONS];
static unsigned graphics_direction_count;
static int graphics_row(int id) {
    return graphics_row_for_id(id);
}
static int graphics_id(int row) {
    return graphics_rows[clamp_index(row, 0, GRAPHICS_ROW_COUNT - 1)].focus_id;
}
static void graphics_layout(void *menu) {
    DWORD mask = ui_menu_screen_mask(menu);
    for (unsigned i = 0; i < graphics_part_count; i++) {
        void *item = graphics_parts[i].item;
        int row = graphics_parts[i].row;
        BOOL visible = row >= graphics_first && row < graphics_first + graphics_visible;
        move_item(item, graphics_parts[i].x, graphics_parts[i].y - graphics_first * graphics_gap);
        if (graphics_parts[i].mode_label)
            visible = visible && graphics_parts[i].mode_index == ((int *)menu)[75];
        row_visible(item, visible, graphics_parts[i].input ? mask : 0);
    }
    row_visible(((void **)menu)[62], FALSE, 0);
    row_visible(((void **)menu)[63], FALSE, 0);
    row_visible(((void **)menu)[73], FALSE, 0);
    for (int r = 0; r < GRAPHICS_ROW_COUNT; r++)
        if (graphics_rows[r].on_layout)
            graphics_rows[r].on_layout(menu, &graphics_row_states[r]);
}
static void graphics_scroll_to(void *menu, int first, BOOL follow) {
    first = clamp_index(first, 0, GRAPHICS_ROW_COUNT - graphics_visible);
    if (first == graphics_first)
        return;
    graphics_first = first;
    if (graphics_reel) {
        float instant = 0;
        reel_move(graphics_reel, first, &instant);
    }
    graphics_layout(menu);
    if (follow) {
        int row = graphics_row(ui_menu_focus_id(menu));
        if (row >= 0 && (row < first || row >= first + graphics_visible)) {
            int id = graphics_id(clamp_index(row, first, first + graphics_visible - 1));
            ui_menu_keep_focus(menu, id);
        }
    }
}
static void __thiscall graphics_scroll_direction(void *item, DWORD key, unsigned device) {
    for (unsigned i = 0; i < graphics_direction_count; i++)
        if (graphics_directions[i].item == item) {
            if (aa_menu_owner && (key == 64 || key == 128)) {
                int row = graphics_row(((int *)item)[key == 64 ? 39 : 40]), first = graphics_first;
                if (row >= 0) {
                    if (row < first)
                        first = row;
                    if (row >= first + graphics_visible)
                        first = row - graphics_visible + 1;
                    graphics_scroll_to(aa_menu_owner, first, FALSE);
                }
            }
            ((DirectionFn)graphics_directions[i].original[28])(item, key, device);
            return;
        }
}
static void graphics_scroll_part(void *item, int row, BOOL input, BOOL mode) {
    if (!readable(item, 404) || graphics_part_count >= 280)
        return;
    unsigned i = graphics_part_count++;
    graphics_parts[i].item = item;
    graphics_parts[i].x = ui_item_x(item);
    graphics_parts[i].y = ui_item_y(item);
    graphics_parts[i].row = row;
    graphics_parts[i].input = input;
    graphics_parts[i].mode_label = mode;
    graphics_parts[i].mode_index = -1;
}
static void graphics_scroll_hook_direction(void *item) {
    if (!item || graphics_direction_count >= GRAPHICS_MAX_DIRECTIONS)
        return;
    for (unsigned i = 0; i < graphics_direction_count; i++)
        if (graphics_directions[i].item == item)
            return;
    void **table = *(void ***)item;
    if (!readable(table - 1, sizeof(graphics_directions[0].table)) || !table[28])
        return;
    unsigned slot = graphics_direction_count++;
    graphics_directions[slot].item = item;
    graphics_directions[slot].original = table;
    memcpy(graphics_directions[slot].table, table - 1, sizeof(graphics_directions[slot].table));
    graphics_directions[slot].table[29] = (void *)graphics_scroll_direction;
    *(void ***)item = graphics_directions[slot].table + 1;
}
static void graphics_scroll_cleanup(void) {
    InterlockedExchange(&graphics_scroll_active, 0);
    InterlockedExchange(&graphics_wheel, 0);
    for (unsigned i = 0; i < graphics_direction_count; i++)
        if (graphics_directions[i].item) {
            *(void ***)graphics_directions[i].item = graphics_directions[i].original;
            graphics_directions[i].item = NULL;
        }
    graphics_direction_count = 0;
    if (graphics_reel) {
        void *old = graphics_reel;
        graphics_reel = NULL;
        ((int *)old)[1]--;
        ((void *(__thiscall *)(void *, unsigned))(*(void ***)old)[0])(old, 1);
    }
    graphics_part_count = 0;
}
static float graphics_scroll_bottom(void *menu, float bottom) {
    void *apply = ((void **)menu)[66];
    if (readable(apply, 180)) {
        float y = ui_item_y(apply), height = ui_item_height(apply) * ((float *)apply)[44];
        int anchor = ((int *)apply)[14] / 3;
        /* Original Apply is a bottom-right anchored native sprite (origin 8).
         * Reserve its actual scaled bounds, including room for the reel cap. */
        if (y > 0 && height > 0 && anchor >= 0 && anchor <= 2) {
            float limit = y - height * anchor * 0.5f - 24 * ((float *)menu)[15];
            if (limit < bottom)
                bottom = limit;
        }
    }
    return bottom;
}
static void graphics_scroll_init(void *menu, float gap) {
    graphics_first = 0;
    graphics_gap = gap;
    graphics_part_count = 0;
    graphics_direction_count = 0;
    graphics_visible = GRAPHICS_ROW_COUNT;
    float size[2];
    UiCanvas *canvas = ui_scope();
    if (canvas) {
        size[0] = canvas->width;
        size[1] = canvas->height;
    } else if (!ui_actual_resolution(size)) {
        size[0] = 1920;
        size[1] = 1080;
    }
    float top = ui_item_y(((void **)menu)[64]),
          bottom = graphics_scroll_bottom(menu, size[1] - 100 * ((float *)menu)[15]);
    graphics_visible = clamp_index((int)((bottom - top) / gap + 0.5f), 1, GRAPHICS_ROW_COUNT);
    for (int r = 0; r < GRAPHICS_ROW_COUNT; r++) {
        const GraphicsRowSpec *spec = &graphics_rows[r];
        GraphicsRowState *st = &graphics_row_states[r];
        if (spec->kind == GFX_ROW_RESOLUTION) {
            graphics_scroll_part(((void **)menu)[64], r, TRUE, FALSE);
            graphics_scroll_part(((void **)menu)[65], r, TRUE, FALSE);
            graphics_scroll_part(st->primary, r, TRUE, FALSE);
            void **begin = ((void ***)menu)[70], **end = ((void ***)menu)[71];
            if (begin && end && (uintptr_t)end >= (uintptr_t)begin &&
                (uintptr_t)end - (uintptr_t)begin < 256 * sizeof(void *) &&
                readable(begin, (uintptr_t)end - (uintptr_t)begin))
                for (void **it = begin; it != end; it++) {
                    unsigned index = graphics_part_count;
                    graphics_scroll_part(*it, r, FALSE, TRUE);
                    if (graphics_part_count > index)
                        graphics_parts[index].mode_index = (int)(it - begin);
                }
        } else if (spec->kind == GFX_ROW_SELECTOR) {
            graphics_scroll_part(st->primary, r, TRUE, FALSE);
            graphics_scroll_part(st->left, r, TRUE, FALSE);
            graphics_scroll_part(st->right, r, TRUE, FALSE);
            graphics_scroll_part(st->extra[0], r, FALSE, FALSE);
        } else {
            graphics_scroll_part(st->primary, r, TRUE, FALSE);
            graphics_scroll_part(st->left, r, FALSE, FALSE);
            graphics_scroll_part(st->right, r, FALSE, FALSE);
            graphics_scroll_part(st->extra[0], r, FALSE, FALSE);
            graphics_scroll_part(st->extra[1], r, FALSE, FALSE);
        }
    }
    if (graphics_visible == GRAPHICS_ROW_COUNT) {
        graphics_layout(menu);
        return;
    }
    graphics_scroll_hook_direction(((void **)menu)[66]);
    for (unsigned i = 0; i < graphics_part_count; i++)
        if (graphics_parts[i].input)
            graphics_scroll_hook_direction(graphics_parts[i].item);
    void *storage = game_allocate(532);
    if (storage)
        graphics_reel = reel_ctor(storage, menu, gap, 1);
    if (graphics_reel) {
        ((int *)graphics_reel)[1]++;
        for (int i = 0; i < GRAPHICS_ROW_COUNT; i++) {
            void *spacer = create_text(L"", 0, i * gap, 3, 1, 0, -1, FALSE, -1, FALSE, TRUE);
            if (spacer) {
                menu_item(spacer, FALSE);
                enable_input(spacer, FALSE);
                show_item(spacer, FALSE);
                ((int *)spacer)[1]++;
                reel_add(graphics_reel, spacer, NULL);
            }
        }
        float bar_bottom = top + (graphics_visible - 0.55f) * gap;
        if (bar_bottom > bottom)
            bar_bottom = bottom;
        reel_limit(graphics_reel, graphics_visible);
        reel_bar(graphics_reel, size[0] * 0.92f, top - gap * 0.45f, bar_bottom, 1, NULL);
    }
    InterlockedExchange(&graphics_scroll_active, 1);
    attach_scroll_window();
    graphics_layout(menu);
}
static void graphics_scroll_tick(void *menu) {
    if (!graphics_part_count)
        return;
    InterlockedExchange(&graphics_scroll_active,
                        graphics_reel && ((int *)menu)[102] == 0 && ui_menu_screen_mask(menu));
    if (graphics_reel) {
        reel_tick(graphics_reel);
        graphics_scroll_to(menu, reel_selection(graphics_reel), TRUE);
    }
    int delta = (int)InterlockedExchange(&graphics_wheel, 0);
    if (delta)
        graphics_scroll_to(menu, graphics_first + delta, TRUE);
    graphics_layout(menu);
}
static BOOL graphics_scroll_wheel(int delta) {
    if (!InterlockedCompareExchange(&graphics_scroll_active, 0, 0))
        return FALSE;
    InterlockedExchangeAdd(&graphics_wheel, delta);
    return TRUE;
}
