#include <math.h>
#include "race_culling_state.h"
#include "race_culling_occluder.h"
#include "race_culling_chunks.h"
#include "race_culling_patches.h"
#include "race_culling_props.h"
#include "race_culling_signs.h"

/* gaSegmentManager::Segment is logical track data: two node indices, a type,
 * spline values and a name. The rendered track blocks live on gaTrackStrip.
 * tickBlocks resolves each block's elVisual through strip+164; force those
 * visuals after the original tick so distance-based hiding cannot remove the
 * road surface. The strip vector is trackManager+2720 (clearTrackPhys). */
/* Types 11/12 are arch/gate strips with blocks around the whole span. Their
 * individual visual origins sit beside or above the road, so hiding only the
 * blocks that pass the lateral test leaves the rest of the arch on screen.
 * Treat the strip as one structure when its local progress reaches the car. */
static __attribute__((unused)) BOOL race_structure_strip_near(BYTE *strip, BYTE *blocks,
                                                              BYTE *end) {
    if (!strip || !blocks || !end || end <= blocks)
        return FALSE;
    int cursor = *((int *)(strip + 56)), cursor_b = *((int *)(strip + 60));
    if (cursor_b > 0 && cursor_b < cursor)
        cursor = cursor_b;
    float first = *((float *)(blocks + 76)), last = *((float *)((end - 88) + 76));
    return cursor >= first - 20.0f && cursor <= last + 20.0f;
}
static void race_culling_strips(BYTE *base) {
    static BYTE seen[10000];
    race_culling_strip_count = race_culling_strip_block_count = race_culling_strip_forced = 0;
    race_culling_block_unique = race_culling_block_duplicate = 0;
    race_building_strips = race_building_blocks = race_building_visible = 0;
    race_culling_block_min = race_culling_block_max = 0;
    memset(seen, 0, sizeof(seen));
    if (!race_culling_visual || !readable(base + 0x7dce7c, 4))
        return;
    void *manager = *(void **)(base + 0x7dce7c);
    if (!readable(manager, 2732))
        return;
    void **begin = *(void ***)((BYTE *)manager + 2720), **end = *(void ***)((BYTE *)manager + 2724);
    if (!begin || !end || end < begin ||
        (size_t)((BYTE *)end - (BYTE *)begin) > 256 * sizeof(void *))
        return;
    race_culling_strip_count = (unsigned)(end - begin);
    race_player_distance = race_culling_player_distance(base);
    /* Photo mode can move the camera far from the car while the race position
     * stays frozen. Advance the prop strips to the camera's along-track
     * position so scenery (road-edge rails, turbines, blocks) spawns where the
     * camera is looking instead of only near the car. Incremental ticks keep
     * model resources loading naturally, unlike a synthetic full-track sweep. */
    float photo_progress = -1.0f;
    void *photo_node = NULL;
    if (race_photo_active && race_culling_strip_tick && race_culling_back_node) {
        float distance = 0.0f, progress = 0.0f, song_len = 0.0f, track_len = 0.0f, zone = 6.0f;
        void *tracker = NULL;
        if (race_culling_player_state(base, &distance, &progress, &tracker) &&
            race_culling_trackgen(base, &song_len, &track_len, &zone) && track_len > 1.0f) {
            void *player = race_culling_camera_player(base);
            float position[3], forward[3];
            if (player && race_camera_player(player, position, forward)) {
                float offset = (race_photo_position[0] - position[0]) * forward[0] +
                               (race_photo_position[1] - position[1]) * forward[1] +
                               (race_photo_position[2] - position[2]) * forward[2];
                photo_progress = progress + offset / track_len;
                if (photo_progress < 0.0f)
                    photo_progress = 0.0f;
                if (photo_progress > 1.0f)
                    photo_progress = 1.0f;
                photo_node = race_culling_back_node(tracker, NULL, NULL);
                if (!photo_node)
                    photo_progress = -1.0f;
            }
        }
    }
    for (void **item = begin; item < end; item++) {
        BYTE *strip = (BYTE *)*item;
        if (!readable(strip, 424))
            continue;
        int type = *((int *)(strip + 212));
        if (type == 13) {
            /* Census the building strip before deciding whether to retain it,
             * so the trace can compare vanilla and retained draws. Each block
             * maps to one visual, so visible blocks are visible draw calls. */
            race_building_strips++;
            BYTE *bb = *(BYTE **)(strip + 152), *be = *(BYTE **)(strip + 156);
            void **vis = *(void ***)(strip + 164);
            if (bb && be && be > bb && (size_t)(be - bb) <= 10000 * 88 &&
                ((size_t)(be - bb) % 88) == 0 && vis && readable(vis, 4) &&
                readable(bb, (size_t)(be - bb))) {
                for (BYTE *block = bb; block < be; block += 88) {
                    int index = *((int *)(block + 80));
                    if (index < 0 || index >= 10000)
                        continue;
                    race_building_blocks++;
                    void *visual = *((void **)((BYTE *)vis + index * 4));
                    if (visual && readable(visual, 132) && *((BYTE *)visual + 20) == 1)
                        race_building_visible++;
                }
            }
        }
        /* Leave destructible special blocks (type 10) vanilla so a wall that
         * has been hit retires instead of being forced back on screen. Distant
         * buildings (type 13) are also vanilla by default: the base game hides
         * a building two units behind the car, and forcing the retained window
         * would keep every building under and behind the track on the draw
         * list. [graphics] retain_buildings keeps the old behaviour for A/B. */
        if (type == 10 || (type == 13 && !race_retain_buildings)) {
            if (type == 13)
                race_culling_building_occluders(base, strip);
            continue;
        }
        if (photo_progress >= 0.0f && photo_node && type != 0 && type != 6 &&
            race_culling_strip_tick)
            race_culling_strip_tick(strip, 1, 0, photo_progress, photo_node);
        race_culling_trim_strip(strip);
        /* The custom road/wall/zone mesh is one elVisualCustom at strip+256.
         * When the road is split into chunks the original type-0 mesh is
         * hidden; everything else is forced visible and its fade window is
         * widened for the backed-out camera. */
        if (type != 0 && type != 6)
            race_culling_force_custom(strip, 1);
        if (race_culling_trace && (race_culling_frames % 120) == 0) {
            void **pool_begin = *(void ***)(strip + 164), **pool_end = *(void ***)(strip + 168);
            unsigned pool = pool_begin && pool_end && pool_end >= pool_begin
                                ? (unsigned)(pool_end - pool_begin)
                                : 0;
            unsigned mesh_v = 0, mesh_t = 0;
            BYTE mesh_visible = 0;
            BYTE *custom = *(BYTE **)(strip + 256);
            if (custom && readable(custom, 180)) {
                BYTE *vb = *(BYTE **)(custom + 156), *ve = *(BYTE **)(custom + 160);
                BYTE *tb = *(BYTE **)(custom + 168), *te = *(BYTE **)(custom + 172);
                if (vb && ve && ve >= vb)
                    mesh_v = (unsigned)((ve - vb) / 40);
                if (tb && te && te >= tb)
                    mesh_t = (unsigned)((te - tb) / 12);
                mesh_visible = *((BYTE *)custom + 20);
            }
            char detail[200];
            snprintf(detail, sizeof(detail),
                     "Culling strip type=%d pool=%u mesh_v=%u mesh_t=%u mesh_visible=%u cursor=%d.",
                     *((int *)(strip + 212)), pool, mesh_v, mesh_t, mesh_visible,
                     *((int *)(strip + 56)));
            log_line(detail);
        }
        BYTE *blocks = *(BYTE **)(strip + 152), *blocks_end = *(BYTE **)(strip + 156);
        if (!blocks || !blocks_end || blocks_end < blocks ||
            (size_t)(blocks_end - blocks) > 10000 * 88 || ((size_t)(blocks_end - blocks) % 88) ||
            !readable(blocks, (size_t)(blocks_end - blocks)))
            continue;
        void **visuals = *(void ***)(strip + 164);
        if (!visuals || !readable(visuals, 4))
            continue;
        unsigned strip_blocks = 0, strip_unique = 0;
        BYTE strip_seen[256] = {0};
        for (BYTE *block = blocks; block < blocks_end; block += 88) {
            int index = *((int *)(block + 80));
            if (index < 0 || index >= 10000)
                continue;
            strip_blocks++;
            if (index < 256 && !strip_seen[index]) {
                strip_seen[index] = 1;
                strip_unique++;
            }
            float progress = *((float *)(block + 76));
            if (race_culling_strip_block_count == 0 || progress < race_culling_block_min)
                race_culling_block_min = progress;
            if (race_culling_strip_block_count == 0 || progress > race_culling_block_max)
                race_culling_block_max = progress;
            if (seen[index])
                race_culling_block_duplicate++;
            else {
                seen[index] = 1;
                race_culling_block_unique++;
            }
            void **slot = (void **)((BYTE *)visuals + index * 4);
            if (!readable(slot, 4))
                continue;
            void *visual = *slot;
            if (!readable(visual, 132))
                continue;
            race_culling_strip_block_count++;
            float *visual_pos = (float *)((BYTE *)visual + 76);
            BOOL building_visual = type == 8 || type == 9 || type == 13;
            BOOL structure_visual = type == 11 || type == 12;
            BOOL hide = FALSE;
            if (building_visual || structure_visual) {
                float pad = *((BYTE *)visual + 20) == 0 ? 1.5f : 0.0f;
                hide = race_occluder_visual_hit(base, visual, pad);
            } else if (race_occluder_foreign(strip, progress)) {
                float pad = *((BYTE *)visual + 20) == 0 ? 3.0f : 0.0f;
                hide = race_occluder_track_hit(visual_pos, 2.0f, pad, 40.0f);
            }
            BOOL held = race_occluder_held(visual, race_culling_frames);
            if (hide)
                race_occluder_hold(visual, race_culling_frames);
            if (hide || held) {
                race_culling_hide_visual(visual, building_visual || structure_visual);
                continue;
            }
            if (race_culling_trace && (race_culling_frames % 120) == 0 &&
                race_occluder_diag_count < 5 && *((BYTE *)visual + 20) == 1 &&
                (race_occluder_track_hit(visual_pos, 30.0f, 0.0f, 200.0f) ||
                 race_occluder_screen_hit(visual_pos, 0.2f))) {
                char candidate[220];
                snprintf(candidate, sizeof(candidate),
                         "Occluder candidate type=%d pos=(%.1f,%.1f,%.1f) progress=%.1f.", type,
                         visual_pos[0], visual_pos[1], visual_pos[2], progress);
                log_line(candidate);
                race_occluder_diag_count++;
            }
            if (*((BYTE *)visual + 20) == 1) {
                *((DWORD *)((BYTE *)visual + 128)) = 0x0FFF;
                *((BYTE *)visual + 137) &= (BYTE)~1;
                continue;
            }
            *((DWORD *)((BYTE *)visual + 128)) = 0x0FFF;
            *((BYTE *)visual + 137) &= (BYTE)~1;
            *((BYTE *)visual + 20) = 1;
            race_culling_visual(visual, 1);
            race_culling_strip_forced++;
        }
        if (race_culling_trace && (race_culling_frames % 120) == 0) {
            void **pool_begin = *(void ***)(strip + 164), **pool_end = *(void ***)(strip + 168);
            unsigned pool = pool_begin && pool_end && pool_end >= pool_begin
                                ? (unsigned)(pool_end - pool_begin)
                                : 0;
            int cursor = *((int *)(strip + 56)), cursor_b = *((int *)(strip + 60));
            if (cursor_b > 0 && cursor_b < cursor)
                cursor = cursor_b;
            float player_step = cursor > 0 ? (float)cursor : 0.0f;
            float first = blocks_end > blocks ? *((float *)(blocks + 76)) : 0.0f;
            float last = blocks_end > blocks ? *((float *)(blocks_end - 88 + 76)) : 0.0f;
            char detail[220];
            snprintf(detail, sizeof(detail),
                     "Culling strip type=%d blocks=%u unique=%u current=%d pool=%u step=%.1f "
                     "span=%.1f..%.1f.",
                     *((int *)(strip + 212)), strip_blocks, strip_unique, *((int *)(strip + 188)),
                     pool, player_step, first, last);
            log_line(detail);
        }
    }
    if (race_culling_trace && (race_culling_frames % 120) == 0 && race_building_strips) {
        char line[180];
        snprintf(line, sizeof(line), "Buildings: mode=%s strips=%u blocks=%u visible=%u.",
                 race_retain_buildings ? "retained" : "vanilla", race_building_strips,
                 race_building_blocks, race_building_visible);
        log_line(line);
    }
}

static void race_culling_counts(BYTE *base) {
    race_culling_cuboid_count = race_culling_segment_count = 0;
    if (readable(base + 0x7dce7c, 4)) {
        void *track = *(void **)(base + 0x7dce7c);
        if (readable(track, 2428)) {
            BYTE *begin = *(BYTE **)((BYTE *)track + 2420), *end = *(BYTE **)((BYTE *)track + 2424);
            if (begin && end >= begin && (size_t)(end - begin) <= 10000 * 144)
                race_culling_cuboid_count = (unsigned)((end - begin) / 144);
        }
    }
    if (readable(base + 0x7e237c, 4)) {
        void *segments = *(void **)(base + 0x7e237c);
        if (readable(segments, 28)) {
            BYTE *begin = *(BYTE **)((BYTE *)segments + 20),
                 *end = *(BYTE **)((BYTE *)segments + 24);
            if (begin && end >= begin && (size_t)(end - begin) <= 10000 * 80)
                race_culling_segment_count = (unsigned)((end - begin) / 80);
        }
    }
}

static void race_culling_frame(void) {
    readable_cache_reset();
    if (!race_culling_enabled)
        return;
    race_culling_frames++;
    BYTE *base = (BYTE *)GetModuleHandleW(NULL);
    race_culling_prewarm(base);
    void *manager = readable(base + 0x7df324, 4) ? *(void **)(base + 0x7df324) : NULL;
    BOOL paused = race_culling_paused(base);
    race_occluder_buildings = race_occluder_blocks = race_occluder_chunks = 0;
    race_occluder_diag_count = 0;
    race_occluder_pose_valid = FALSE;
    race_occluder_block = -1;
    if (race_hide_occluders) {
        race_occluder_pose_valid =
            race_culling_player_pose(base, race_occluder_pos, race_occluder_fwd);
        if (race_occluder_pose_valid) {
            float distance = race_culling_player_distance(base);
            int estimate = race_culling_block_distance > 0.01f
                               ? (int)(distance / race_culling_block_distance + 0.5f)
                               : -1;
            race_occluder_block = race_occluder_locate_block(estimate);
        }
    }
    race_occluder_build_track();
    race_occluder_build_camera(base);
    race_occluder_prune(race_culling_frames);
    race_culling_apply(manager, paused);
    race_culling_strips(base);
    race_culling_sign_tick(base);
    race_culling_road_chunks_apply();
    race_culling_props(base);
    race_culling_ramps(base);
    if (!race_culling_trace)
        return;
    if (!race_culling_trace_announced) {
        race_culling_trace_announced = TRUE;
        log_line("Culling trace enabled.");
    }
    race_culling_counts(base);
    if ((race_culling_frames % 120) != 0)
        return;
    char line[560];
    snprintf(line, sizeof(line),
             "Culling trace frame %u manager=%p volumes=%u valid=%u forced=%u props=%u "
             "prop_forced=%u ramps=%u ramp_forced=%u strips=%u blocks=%u block_forced=%u "
             "block_span=%.3f..%.3f block_unique=%u block_dup=%u cuboids=%u segments=%u paused=%d "
             "occluders=%u/%u/%u track_points=%u occluder_block=%d screen_camera=%d",
             race_culling_frames, manager, race_culling_volume_count, race_culling_valid_count,
             race_culling_forced_count, race_culling_prop_count, race_culling_prop_forced,
             race_culling_ramp_count, race_culling_ramp_forced, race_culling_strip_count,
             race_culling_strip_block_count, race_culling_strip_forced, race_culling_block_min,
             race_culling_block_max, race_culling_block_unique, race_culling_block_duplicate,
             race_culling_cuboid_count, race_culling_segment_count, paused ? 1 : 0,
             race_occluder_buildings, race_occluder_blocks, race_occluder_chunks,
             race_occluder_track_count, race_occluder_block, race_occluder_camera_valid ? 1 : 0);
    log_line(line);
    if (race_occluder_track_count) {
        char xyz[220];
        snprintf(xyz, sizeof(xyz),
                 "Occluder xyz: player=(%.1f,%.1f,%.1f) road_first=(%.1f,%.1f,%.1f) "
                 "road_last=(%.1f,%.1f,%.1f).",
                 race_occluder_pos[0], race_occluder_pos[1], race_occluder_pos[2],
                 race_occluder_track[0][0], race_occluder_track[0][1], race_occluder_track[0][2],
                 race_occluder_track[race_occluder_track_count - 1][0],
                 race_occluder_track[race_occluder_track_count - 1][1],
                 race_occluder_track[race_occluder_track_count - 1][2]);
        log_line(xyz);
    }
}
