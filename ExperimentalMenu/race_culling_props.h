/* Part of race_culling.h: prop/ramp snapshots, behind-window retention and strip block trimming. */
static BOOL race_culling_paused(BYTE *base) {
    if (!readable(base + 0x7d6668, 4))
        return FALSE;
    void *race = *(void **)(base + 0x7d6668);
    return readable(race, 13) && *((BYTE *)race + 12) != 0;
}

static void race_culling_apply(void *manager, BOOL paused) {
    race_culling_volume_count = race_culling_valid_count = race_culling_forced_count = 0;
    if (!readable(manager, 36))
        return;
    void **begin = *(void ***)((BYTE *)manager + 28), **end = *(void ***)((BYTE *)manager + 32);
    if (!begin || !end || end < begin || (BYTE *)end - (BYTE *)begin > 32768)
        return;
    race_culling_volume_count = (unsigned)(end - begin);
    for (void **item = begin; item < end; item++) {
        void *volume = *item;
        if (!readable(volume, 316))
            continue;
        race_culling_valid_count++;
        /* All twelve viewport counters, not just the four the tick helper
         * samples, so split-screen and replay views stay eligible too. */
        for (int view = 0; view < 12; view++)
            *((WORD *)((BYTE *)volume + 124 + view * 2)) = 1;
        if (!paused)
            continue;
        race_culling_forced_count++;
        for (int view = 0; view < 4; view++) {
            if (race_culling_force_visible)
                race_culling_force_visible(volume, view, 1);
            if (race_culling_on_visible)
                race_culling_on_visible(volume, view, 1);
        }
    }
}

#define RACE_SNAPSHOT_MAX 1024
static void *race_prop_snapshot[RACE_SNAPSHOT_MAX], *race_prop_vtable[RACE_SNAPSHOT_MAX];
static unsigned race_prop_snapshot_count;
static void *race_node_snapshot[RACE_SNAPSHOT_MAX], *race_node_vtable[RACE_SNAPSHOT_MAX];
static unsigned race_node_snapshot_count;
static void *race_prop_manager;

/* The trigger manager stores the player's world transform in
 * ms_transPlayers; the same matrix used by trigger tests. Project a prop onto
 * the car's forward axis to decide whether it is still inside the tier's
 * behind window. */
static BOOL race_culling_player_pose(BYTE *base, float *pos, float *fwd) {
    if (!readable(base + 0x7a4998, 48))
        return FALSE;
    const float *m = (const float *)(base + 0x7a4998);
    pos[0] = m[9];
    pos[1] = m[10];
    pos[2] = m[11];
    fwd[0] = m[6];
    fwd[1] = m[7];
    fwd[2] = m[8];
    float length = fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2];
    if (!(length > 0.0001f))
        return FALSE;
    length = sqrtf(length);
    fwd[0] /= length;
    fwd[1] /= length;
    fwd[2] /= length;
    return TRUE;
}
static BOOL race_prop_along_ok(const float *pos) {
    if (!race_prop_gate_active)
        return TRUE;
    float dx = pos[0] - race_prop_gate_pos[0], dy = pos[1] - race_prop_gate_pos[1],
          dz = pos[2] - race_prop_gate_pos[2];
    float along =
        dx * race_prop_gate_fwd[0] + dy * race_prop_gate_fwd[1] + dz * race_prop_gate_fwd[2];
    return along >= -race_prop_gate_behind && along <= race_prop_gate_ahead;
}
/* Always reject dead props/nodes. When a tier window is active also reject
 * entries farther behind than the retained block window. */
static BOOL race_prop_keep(void *object, size_t dead_offset) {
    if (!object || !readable(object, 8))
        return FALSE;
    if (dead_offset && readable((BYTE *)object + dead_offset, 1) &&
        *((BYTE *)object + dead_offset) != 0)
        return FALSE;
    if (!race_prop_gate_active)
        return TRUE;
    if (dead_offset == 493) {
        BYTE *prop = (BYTE *)object;
        void *visual = readable(prop + 288, 4) ? *(void **)(prop + 288) : NULL;
        if (!visual || !readable(visual, 132))
            return TRUE;
        return race_prop_along_ok((float *)((BYTE *)visual + 76));
    }
    if (dead_offset == 121) {
        BYTE *node = (BYTE *)object;
        void **begin = readable(node + 40, 4) ? *(void ***)(node + 40) : NULL,
             **end = readable(node + 44, 4) ? *(void ***)(node + 44) : NULL;
        if (!begin || !end || end < begin || (BYTE *)end - (BYTE *)begin > 2000 * 4)
            return TRUE;
        for (void **item = begin; item < end; item++) {
            BYTE *piece = (BYTE *)*item;
            if (!readable(piece, 132))
                continue;
            void *visual = readable(piece + 16, 4) ? *(void **)(piece + 16) : NULL;
            if (!visual || !readable(visual, 132))
                continue;
            return race_prop_along_ok((float *)((BYTE *)visual + 76));
        }
    }
    return TRUE;
}

/* gaPropManager.tick drops props/nodes from the active vectors once their own
 * tick/setup call says they are inactive. The object is still alive (usually
 * asleep), and the vector keeps its capacity, so re-append the snapshot entry
 * at the current end when it is missing. The vtable check rejects entries that
 * were destroyed and reused. */
static unsigned race_culling_readd(void **vector, size_t object_size, void **snapshot,
                                   void **vtable, unsigned *count, size_t dead_offset) {
    if (!vector)
        return 0;
    void **begin = (void **)vector[0], **end = (void **)vector[1], **cap = (void **)vector[2];
    if (!begin || !end || !cap || end < begin || cap < end)
        return 0;
    if ((size_t)((BYTE *)cap - (BYTE *)begin) > 20000 * 4)
        return 0;
    unsigned readded = 0;
    for (void **item = begin; item < end; item++) {
        void *object = *item;
        if (!readable(object, object_size))
            continue;
        if (!race_prop_keep(object, dead_offset))
            continue;
        BOOL known = FALSE;
        for (unsigned i = 0; i < *count; i++)
            if (snapshot[i] == object) {
                known = TRUE;
                break;
            }
        if (!known && *count < RACE_SNAPSHOT_MAX) {
            snapshot[*count] = object;
            vtable[*count] = *(void **)object;
            (*count)++;
        }
    }
    if (dead_offset) {
        unsigned kept = 0;
        for (unsigned i = 0; i < *count; i++) {
            void *object = snapshot[i];
            if (!race_prop_keep(object, dead_offset))
                continue;
            snapshot[kept] = object;
            vtable[kept] = vtable[i];
            kept++;
        }
        *count = kept;
    }
    for (unsigned i = 0; i < *count; i++) {
        void *object = snapshot[i];
        BOOL present = FALSE;
        for (void **item = begin; item < end; item++)
            if (*item == object) {
                present = TRUE;
                break;
            }
        if (present)
            continue;
        if (!readable(object, object_size) || *(void **)object != vtable[i])
            continue;
        if (end + 1 > cap) {
            size_t used = (size_t)((BYTE *)end - (BYTE *)begin) / 4;
            size_t next = used + 16;
            BYTE *fresh =
                race_culling_operator_new ? (BYTE *)race_culling_operator_new(next * 4) : NULL;
            if (!fresh)
                continue;
            memcpy(fresh, begin, used * 4);
            ((void **)fresh)[used] = object;
            vector[0] = fresh;
            vector[1] = fresh + (used + 1) * 4;
            vector[2] = fresh + next * 4;
            begin = (void **)fresh;
            end = begin + used + 1;
            cap = begin + next;
            readded++;
            continue;
        }
        *end = object;
        end++;
        vector[1] = end;
        readded++;
    }
    return readded;
}

static void race_culling_props(BYTE *base) {
    static BOOL announced;
    race_culling_prop_count = race_culling_prop_forced = 0;
    if (!race_culling_visual) {
        if (!race_culling_visual_announced) {
            race_culling_visual_announced = TRUE;
            log_line("Culling prop visibility bridge unavailable; trigger culling fallback only.");
        }
        return;
    }
    if (!readable(base + 0x7e3080, 4))
        return;
    void *manager = *(void **)(base + 0x7e3080);
    if (!readable(manager, 484))
        return;
    if (manager != race_prop_manager) {
        race_prop_manager = manager;
        race_prop_snapshot_count = race_node_snapshot_count = 0;
    }
    float pose[3], forward[3];
    BOOL pose_ok = race_retention_tier > 0 && race_culling_player_pose(base, pose, forward);
    float behind_world = (float)race_window_behind * race_culling_block_distance;
    float ahead_world = (float)race_window_ahead * race_culling_block_distance;
    if (ahead_world < 600.0f)
        ahead_world = 600.0f;
    if (pose_ok && behind_world > 0.0f) {
        race_prop_gate_active = TRUE;
        race_prop_gate_behind = behind_world;
        race_prop_gate_ahead = ahead_world;
        memcpy(race_prop_gate_pos, pose, sizeof(pose));
        memcpy(race_prop_gate_fwd, forward, sizeof(forward));
    } else {
        race_prop_gate_active = FALSE;
    }
    unsigned prop_readd =
        race_culling_readd((void **)((BYTE *)manager + 448), 572, race_prop_snapshot,
                           race_prop_vtable, &race_prop_snapshot_count, 493);
    prop_readd += race_culling_readd((void **)((BYTE *)manager + 460), 572, race_prop_snapshot,
                                     race_prop_vtable, &race_prop_snapshot_count, 493);
    unsigned node_readd =
        race_culling_readd((void **)((BYTE *)manager + 472), 52, race_node_snapshot,
                           race_node_vtable, &race_node_snapshot_count, 121);
    if (race_culling_trace && (race_culling_frames % 120) == 0) {
        void **pb = *(void ***)((BYTE *)manager + 460), **pe = *(void ***)((BYTE *)manager + 464);
        unsigned active = (pb && pe && pe >= pb) ? (unsigned)(pe - pb) : 0;
        char line[220];
        snprintf(line, sizeof(line), "Culling props: active=%u snapshots=%u/%u readd=%u/%u.",
                 active, race_prop_snapshot_count, race_node_snapshot_count, prop_readd,
                 node_readd);
        log_line(line);
    }
    /* gaPropManager keeps its ticking props in the vector at +460. The +448
     * vector is only the add/dedupe list and is normally empty, which made the
     * old code report props=0 and skip the road-edge prop visuals. Grouped
     * destructibles (breakable walls) are gaPropNodes in the +472 vector; each
     * node owns DamagePiece pointers at +40 and each piece's visual is +16. */
    void **begin = *(void ***)((BYTE *)manager + 460), **end = *(void ***)((BYTE *)manager + 464);
    if (begin && end && end >= begin && (BYTE *)end - (BYTE *)begin <= 20000 * 4) {
        race_culling_prop_count = (unsigned)(end - begin);
        if (!announced) {
            announced = TRUE;
            char line[160];
            snprintf(line, sizeof(line), "Culling props: manager=%p active=%u.", manager,
                     race_culling_prop_count);
            log_line(line);
        }
        for (void **item = begin; item < end; item++) {
            void *prop = *item;
            if (!readable(prop, 572))
                continue;
            /* forceBreak sets +493 once the prop is broken and hides its
             * visual. Keep forcing only intact props so a smashed wall clears.
             * The tier gate also drops props that have fallen behind the
             * retained window instead of keeping them for the whole race. */
            if (!race_prop_keep(prop, 493))
                continue;
            void *visual = *(void **)((BYTE *)prop + 288);
            if (!readable(visual, 132))
                continue;
            /* Do not touch gaPropBase+496/+464. Those drive the prop's own
             * setVisible bookkeeping; clearing them made destructible props
             * (barricades/fences) stop drawing. Only push the visual itself. */
            *((DWORD *)((BYTE *)visual + 128)) = 0x0FFF;
            *((BYTE *)visual + 137) &= (BYTE)~1; /* disable view-frustum culling */
            *((BYTE *)visual + 20) = 1;
            race_culling_visual(visual, 1);
            race_culling_prop_forced++;
        }
    }
    void **nbegin = *(void ***)((BYTE *)manager + 472), **nend = *(void ***)((BYTE *)manager + 476);
    if (!nbegin || !nend || nend < nbegin || (BYTE *)nend - (BYTE *)nbegin > 20000 * 4)
        return;
    for (void **item = nbegin; item < nend; item++) {
        BYTE *node = (BYTE *)*item;
        if (!readable(node, 122))
            continue;
        if (!race_prop_keep(node, 121))
            continue; /* damaged/behind: let it clear */
        void **pbegin = *(void ***)(node + 40), **pend = *(void ***)(node + 44);
        if (!pbegin || !pend || pend < pbegin || (BYTE *)pend - (BYTE *)pbegin > 2000 * 4)
            continue;
        for (void **piece_item = pbegin; piece_item < pend; piece_item++) {
            BYTE *piece = (BYTE *)*piece_item;
            if (!readable(piece, 132))
                continue;
            void *visual = *(void **)(piece + 16);
            if (!readable(visual, 132))
                continue;
            /* Leave the piece's own visible flag alone: a broken-off piece is
             * hidden by gaPropNodes and must stay hidden. Only widen its draw
             * mask and clear the frustum flag. */
            *((DWORD *)((BYTE *)visual + 128)) = 0x0FFF;
            *((BYTE *)visual + 137) &= (BYTE)~1;
            race_culling_prop_forced++;
        }
    }
    race_prop_gate_active = FALSE;
}

static float race_culling_player_distance(BYTE *base);
static void race_culling_ramps(BYTE *base) {
    race_culling_ramp_count = race_culling_ramp_forced = 0;
    if (!race_culling_visual)
        return;
    BOOL gate = race_retention_tier > 0;
    float player = gate ? race_culling_player_distance(base) : 0.0f;
    float behind_world = (float)race_window_behind * race_culling_block_distance;
    float ahead_world = (float)race_window_ahead * race_culling_block_distance;
    if (ahead_world < 600.0f)
        ahead_world = 600.0f;
    if (!readable(base + 0x7db0cc, 4))
        return;
    void *manager = *(void **)(base + 0x7db0cc);
    if (!readable(manager, 44))
        return;
    BYTE *begin = *(BYTE **)((BYTE *)manager + 36), *end = *(BYTE **)((BYTE *)manager + 40);
    if (!begin || !end || end < begin || (size_t)(end - begin) > 10000 * 24)
        return;
    race_culling_ramp_count = (unsigned)((end - begin) / 24);
    for (BYTE *ramp = begin; ramp < end; ramp += 24) {
        if (gate && readable(ramp + 12, 4)) {
            float delta = *((float *)(ramp + 12)) - player;
            if (delta < -behind_world || delta > ahead_world)
                continue;
        }
        void *visual = *(void **)ramp;
        if (!readable(visual, 132))
            continue;
        *((BYTE *)visual + 20) = 1;
        *((DWORD *)((BYTE *)visual + 128)) = 0x0FFF;
        *((BYTE *)visual + 137) &= (BYTE)~1; /* disable view-frustum culling */
        race_culling_visual(visual, 1);
        race_culling_ramp_forced++;
    }
}

/* Bound the retained visual blocks to the tier's behind + ahead window. The
 * original erase is suppressed by the retention patch, so trim here and hide
 * the pool visuals that leave the window before compacting the block vector. */
static float race_culling_player_distance(BYTE *base) {
    if (!readable(base + 0x7d5930, 4))
        return 0.0f;
    void *players = *(void **)(base + 0x7d5930);
    if (!readable(players, 52))
        return 0.0f;
    void *list = *(void **)((BYTE *)players + 48);
    if (!readable(list, 4))
        return 0.0f;
    void *local = *(void **)list;
    if (!readable(local, 8))
        return 0.0f;
    void *tracker = *(void **)((BYTE *)local + 4);
    if (!readable(tracker, 124))
        return 0.0f;
    return *((float *)((BYTE *)tracker + 120));
}
static void race_culling_hide_block(BYTE *blocks, BYTE *block, void **visuals) {
    int index = *((int *)(block + 80));
    if (index < 0 || !visuals)
        return;
    void **slot = (void **)((BYTE *)visuals + index * 4);
    if (!readable(slot, 4))
        return;
    void *visual = *slot;
    if (!visual || !readable(visual, 132))
        return;
    *((BYTE *)visual + 20) = 0;
    *((DWORD *)((BYTE *)visual + 128)) = 0;
    if (race_culling_visual)
        race_culling_visual(visual, 0);
    (void)blocks;
}
static void race_culling_trim_strip(BYTE *strip) {
    if (race_photo_active)
        return; /* photo mode keeps every spawned block */
    if (race_window_behind <= 0 && race_window_ahead <= 0)
        return;
    BYTE *blocks = *(BYTE **)(strip + 152), *blocks_end = *(BYTE **)(strip + 156);
    if (!blocks || !blocks_end || blocks_end < blocks || ((size_t)(blocks_end - blocks) % 88))
        return;
    size_t count = (size_t)(blocks_end - blocks) / 88;
    if (!count)
        return;
    /* Block +76 stores the strip's spawn cursor value, and tick() advances that
     * cursor to the car's node index as it spawns. Use the cursor itself as the
     * window centre; the car's world distance is a different coordinate space
     * and sliding it against block steps pushed the window to the list end. */
    int cursor = *((int *)(strip + 56)), cursor_b = *((int *)(strip + 60));
    if (cursor_b > 0 && cursor_b < cursor)
        cursor = cursor_b;
    float player_step = cursor > 0 ? (float)cursor : 0.0f;
    size_t player_index = 0;
    while (player_index < count && *((float *)(blocks + player_index * 88 + 76)) < player_step)
        player_index++;
    size_t keep_start =
        player_index > (size_t)race_window_behind ? player_index - (size_t)race_window_behind : 0;
    size_t keep_end = player_index + (size_t)race_window_ahead;
    if (keep_end > count)
        keep_end = count;
    if (keep_start == 0 && keep_end == count)
        return;
    void **visuals = *(void ***)(strip + 164);
    for (size_t i = 0; i < keep_start; i++)
        race_culling_hide_block(blocks, blocks + i * 88, visuals);
    for (size_t i = keep_end; i < count; i++)
        race_culling_hide_block(blocks, blocks + i * 88, visuals);
    size_t keep = keep_end - keep_start;
    memmove(blocks, blocks + keep_start * 88, keep * 88);
    *(BYTE **)(strip + 156) = blocks + keep * 88;
}
