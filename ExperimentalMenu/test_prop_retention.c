/* Verifies that retained props stop being forced once they are broken and
 * that the barricade/ramp release window is widened to the retained behind
 * window. gaPropBase.forceBreak sets byte +493 and hides the prop visual, so
 * forcing that prop visible kept smashed walls on screen; the barricade tick
 * releases its pooled prop at -30, which culled the walls beside ramps. */
#include "engine_menu.c"
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c);                                        \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)
static unsigned visual_calls;
static void __cdecl force_visual(void *visual, BYTE visible) {
    (void)visual;
    if (visible)
        visual_calls++;
}
/* readable() cache probe: the helper runs on a second thread to prove that the
 * per-frame cache is only trusted by the thread that reset it. */
static void *readable_probe_address;
static BOOL readable_probe_result;
static DWORD WINAPI readable_probe_thread(void *unused) {
    (void)unused;
    readable_probe_result = readable(readable_probe_address, 1);
    return 0;
}
/* Reference implementation of the old per-chunk triangle scan. */
static unsigned reference_chunk_triangles(const int *tris, unsigned total, unsigned ext_start,
                                          unsigned ext_end, unsigned *out) {
    unsigned n = 0;
    for (unsigned t = 0; t < total; t++) {
        const int *tri = tris + (size_t)t * 3;
        int a = tri[0], b = tri[1], c = tri[2];
        if (a >= (int)ext_start && a < (int)ext_end && b >= (int)ext_start && b < (int)ext_end &&
            c >= (int)ext_start && c < (int)ext_end)
            out[n++] = t;
    }
    return n;
}
int main(void) {
    enum { PROPS = 2 };
    BYTE *base = VirtualAlloc(NULL, 0x900000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    BYTE *manager = VirtualAlloc(NULL, 484, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    CHECK(base && manager);
    BYTE *prop[PROPS], *visual[PROPS];
    void *prop_vector[PROPS];
    for (int i = 0; i < PROPS; i++) {
        prop[i] = VirtualAlloc(NULL, 572, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        visual[i] = VirtualAlloc(NULL, 132, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        CHECK(prop[i] && visual[i]);
        *((void **)prop[i]) = (void *)(size_t)(0x1000 + i * 256);
        *((void **)(prop[i] + 288)) = visual[i];
        prop_vector[i] = prop[i];
    }
    /* Prop 0 is intact, prop 1 has been broken. */
    *((BYTE *)prop[1] + 493) = 1;
    *((void ***)(manager + 448)) = NULL;
    *((void ***)(manager + 452)) = NULL;
    *((void ***)(manager + 456)) = NULL;
    *((void ***)(manager + 460)) = prop_vector;
    *((void ***)(manager + 464)) = prop_vector + PROPS;
    *((void ***)(manager + 468)) = prop_vector + PROPS;
    *((void ***)(manager + 472)) = NULL;
    *((void ***)(manager + 476)) = NULL;
    *((void ***)(manager + 480)) = NULL;
    *((void **)(base + 0x7e3080)) = manager;
    CHECK(ReRiffConfigureCullingVisible(force_visual));
    race_culling_props(base);
    CHECK(*((BYTE *)visual[0] + 20) == 1);
    CHECK(*((BYTE *)visual[1] + 20) == 0);
    CHECK(visual_calls == 1);

    /* A broken prop is never added to the snapshot or re-appended. */
    void *vec[3] = {prop_vector, prop_vector + 1, prop_vector + PROPS};
    void *snapshot[4], *vtable[4];
    unsigned count = 0;
    prop_vector[0] = prop[1];
    vec[1] = prop_vector + 1;
    CHECK(race_culling_readd(vec, 572, snapshot, vtable, &count, 493) == 0);
    CHECK(count == 0);

    /* An intact prop is snapshotted and re-appended after the game drops it. */
    prop_vector[0] = prop[0];
    vec[1] = prop_vector + 1;
    CHECK(race_culling_readd(vec, 572, snapshot, vtable, &count, 493) == 0);
    CHECK(count == 1 && snapshot[0] == prop[0]);
    vec[1] = prop_vector;
    CHECK(race_culling_readd(vec, 572, snapshot, vtable, &count, 493) == 1);
    CHECK(vec[1] == prop_vector + 1 && prop_vector[0] == prop[0]);

    /* Once intact prop 0 breaks it leaves the snapshot and is not re-appended. */
    *((BYTE *)prop[0] + 493) = 1;
    vec[1] = prop_vector;
    CHECK(race_culling_readd(vec, 572, snapshot, vtable, &count, 493) == 0);
    CHECK(count == 0);

    /* The tier window is expressed in strip blocks and converted to world
     * units. A prop behind that window leaves the snapshot and is not forced;
     * a prop ahead of it remains retained. */
    float *pose = (float *)(base + 0x7a4998);
    memset(pose, 0, 48);
    pose[0] = 1;
    pose[4] = 1;
    pose[8] = 1;
    race_retention_tier = 10;
    race_window_behind = 100;
    race_culling_block_distance = 1.0f;
    *((BYTE *)prop[0] + 493) = 0;
    float *translation = (float *)(visual[0] + 76);
    translation[0] = 0;
    translation[1] = 0;
    translation[2] = -200;
    prop_vector[0] = prop[0];
    prop_vector[1] = prop[1];
    *((void ***)(manager + 460)) = prop_vector;
    *((void ***)(manager + 464)) = prop_vector + 2;
    *((void ***)(manager + 468)) = prop_vector + 2;
    *((BYTE *)visual[0] + 20) = 0;
    race_culling_props(base);
    CHECK(*((BYTE *)visual[0] + 20) == 0);
    translation[2] = 200;
    race_culling_props(base);
    CHECK(*((BYTE *)visual[0] + 20) == 1);
    race_retention_tier = 0;

    /* The -30 release literal becomes the retained behind window. */
    double *barricade = (double *)(base + 0x23afd7), *ramp = (double *)(base + 0x23c940);
    *barricade = -30.0;
    *ramp = -30.0;
    CHECK(race_culling_widen_behind(base, 512.0));
    CHECK(*barricade == -512.0 && *ramp == -512.0);
    CHECK(race_culling_widen_behind(base, 512.0));
    CHECK(*barricade == -512.0 && *ramp == -512.0);
    CHECK(race_culling_widen_behind(base, 300.0));
    CHECK(*barricade == -300.0 && *ramp == -300.0);
    /* Occluder track-crossing helpers. A point on the current road is hidden;
     * a parallel or elevated point is not. */
    BYTE strip_hdr[424] = {0};
    race_hide_occluders = TRUE;
    race_occluder_pose_valid = TRUE;
    race_occluder_pos[0] = race_occluder_pos[1] = race_occluder_pos[2] = 0;
    race_occluder_fwd[0] = 0;
    race_occluder_fwd[1] = 0;
    race_occluder_fwd[2] = 1;
    *((int *)(strip_hdr + 56)) = 100;
    race_occluder_track_count = 5;
    float track[5][3] = {{0, 0, 0}, {0, 0, 20}, {0, 0, 60}, {0, 0, 120}, {0, 0, 240}};
    memcpy(race_occluder_track, track, sizeof(track));
    float near_road[3] = {0, 0, 80}, side[3] = {20, 0, 80}, high[3] = {0, 20, 80},
          edge[3] = {9, 0, 80}, outside[3] = {11, 0, 80};
    CHECK(race_occluder_track_hit(near_road, 4.0f, 0.0f, 12.0f));
    CHECK(!race_occluder_track_hit(side, 4.0f, 0.0f, 12.0f));
    CHECK(!race_occluder_track_hit(high, 3.0f, 0.0f, 12.0f));
    CHECK(race_occluder_track_hit(high, 3.0f, 0.0f, 60.0f));
    CHECK(race_occluder_track_hit(edge, 4.0f, 0.0f, 12.0f));
    CHECK(!race_occluder_track_hit(outside, 4.0f, 0.0f, 12.0f));
    CHECK(race_occluder_track_hit(outside, 4.0f, 4.0f, 12.0f));
    /* Screen-space line of sight uses the real camera pose. A point over the
     * road is hidden; the same offset far to the side is not. */
    race_occluder_camera_valid = TRUE;
    race_occluder_camera_pos[0] = 0;
    race_occluder_camera_pos[1] = 0;
    race_occluder_camera_pos[2] = -10;
    race_occluder_camera_right[0] = 1;
    race_occluder_camera_right[1] = 0;
    race_occluder_camera_right[2] = 0;
    race_occluder_camera_fwd[0] = 0;
    race_occluder_camera_fwd[1] = 0;
    race_occluder_camera_fwd[2] = 1;
    race_occluder_camera_fov = 90.0f;
    race_screen_aspect = 16.0f / 9.0f;
    float screen_road[3] = {0, 0, 50}, screen_side[3] = {20, 0, 50}, screen_edge[3] = {13, 0, 50},
          screen_near_side[3] = {10, 0, 50}, screen_behind[3] = {0, 0, -20},
          screen_high[3] = {0, 50, 50}, screen_overhead[3] = {0, 150, 50},
          screen_below[3] = {0, -120, 50};
    CHECK(race_occluder_screen_hit(screen_road, 0.0f));
    CHECK(!race_occluder_screen_hit(screen_side, 0.0f));
    CHECK(!race_occluder_screen_hit(screen_edge, 0.0f));
    CHECK(race_occluder_screen_hit(screen_near_side, 0.0f));
    CHECK(!race_occluder_screen_hit(screen_behind, 0.0f));
    CHECK(race_occluder_screen_hit(screen_high, 0.0f));
    CHECK(race_occluder_screen_hit(screen_overhead, 0.0f));
    CHECK(!race_occluder_screen_hit(screen_below, 0.0f));
    /* Ordinary buildings use the narrow band; track arches use the wide one. */
    float wide_origin[3] = {18, 0, 50};
    CHECK(!race_occluder_screen_hit(wide_origin, 0.0f));
    CHECK(race_occluder_screen_hit_extra(wide_origin, 0.0f, 24.0f));
    BYTE arch_strip[424] = {0}, arch_blocks[2 * 88] = {0};
    *((int *)(arch_strip + 56)) = 50;
    *((float *)(arch_blocks + 76)) = 40.0f;
    *((float *)(arch_blocks + 88 + 76)) = 60.0f;
    CHECK(race_structure_strip_near(arch_strip, arch_blocks, arch_blocks + 2 * 88));
    *((int *)(arch_strip + 56)) = 10;
    CHECK(!race_structure_strip_near(arch_strip, arch_blocks, arch_blocks + 2 * 88));
    *((int *)(arch_strip + 56)) = 90;
    CHECK(!race_structure_strip_near(arch_strip, arch_blocks, arch_blocks + 2 * 88));
    RaceRoadChunk protected_chunk = {0}, behind_chunk = {0}, outside_chunk = {0};
    protected_chunk.start_block = 100;
    protected_chunk.end_block = 156;
    behind_chunk.start_block = 70;
    behind_chunk.end_block = 95;
    outside_chunk.start_block = 400;
    outside_chunk.end_block = 456;
    float zero_sample[3] = {0, 0, 0}, good_sample[3] = {1, 2, 3};
    CHECK(!race_occluder_sample_valid(zero_sample));
    CHECK(race_occluder_sample_valid(good_sample));
    CHECK(race_chunk_near_player(&protected_chunk, 60));
    CHECK(race_chunk_near_player(&protected_chunk, 120));
    CHECK(race_chunk_near_player(&behind_chunk, 110));
    CHECK(!race_chunk_near_player(&behind_chunk, 125));
    CHECK(!race_chunk_near_player(&outside_chunk, 60));
    CHECK(!race_chunk_near_player(&protected_chunk, -1));
    BYTE hide_strip[424] = {0}, hide_custom[180] = {0};
    void *hide_rails[9] = {0};
    *(void **)(hide_strip + 256) = hide_custom;
    for (int i = 0; i < 9; i++) {
        hide_rails[i] = VirtualAlloc(NULL, 132, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        CHECK(hide_rails[i]);
        *((BYTE *)hide_rails[i] + 20) = 1;
        *(void **)(hide_strip + 268 + i * 4) = hide_rails[i];
    }
    race_culling_force_custom(hide_strip, 0);
    CHECK(*((BYTE *)hide_custom + 20) == 0);
    for (int i = 0; i < 9; i++)
        CHECK(*((BYTE *)hide_rails[i] + 20) == 0);
    unsigned prev_show_calls = visual_calls;
    race_culling_force_custom(hide_strip, 1);
    CHECK(*((BYTE *)hide_custom + 20) == 1);
    for (int i = 0; i < 9; i++)
        CHECK(*((BYTE *)hide_rails[i] + 20) == 1);
    CHECK(visual_calls == prev_show_calls + 9);
    for (int i = 0; i < 9; i++)
        VirtualFree(hide_rails[i], 0, MEM_RELEASE);
    RaceRoadChunk loop_chunk = {0};
    loop_chunk.start_block = 500;
    loop_chunk.end_block = 556;
    CHECK(race_chunk_should_hide(&loop_chunk, 100, 0.0f, TRUE));
    CHECK(race_chunk_should_hide(&loop_chunk, 100, 50.0f, TRUE));
    CHECK(race_chunk_should_hide(&loop_chunk, 100, 150.0f, TRUE));
    CHECK(race_chunk_should_hide(&loop_chunk, 100, 300.0f, TRUE));
    CHECK(!race_chunk_should_hide(&loop_chunk, 100, 650.0f, TRUE));
    CHECK(!race_chunk_should_hide(&loop_chunk, 100, 300.0f, FALSE));
    CHECK(!race_chunk_should_hide(&loop_chunk, 470, 300.0f, TRUE));
    CHECK(!race_chunk_should_hide(&loop_chunk, 520, 0.0f, TRUE));
    /* Segment-to-segment foreign chunk crossing checks: catch perpendicular
     * crossings between sparse 28 m samples and low loop arms, while sparing
     * high overpasses, parallel tracks and adjacent continuous track seams. */
    race_hide_occluders = TRUE;
    race_hide_foreign_road = TRUE;
    race_occluder_pose_valid = TRUE;
    race_occluder_track_count = 3;
    race_occluder_track[0][0] = 0;
    race_occluder_track[0][1] = 0;
    race_occluder_track[0][2] = 0;
    race_occluder_track[1][0] = 0;
    race_occluder_track[1][1] = 0;
    race_occluder_track[1][2] = 40;
    race_occluder_track[2][0] = 0;
    race_occluder_track[2][1] = 0;
    race_occluder_track[2][2] = 80;
    race_occluder_track_block[0] = 0;
    race_occluder_track_block[1] = 15;
    race_occluder_track_block[2] = 30;
    RaceRoadChunk cross_mid = {0}, loop_arm = {0}, high_pass = {0}, parallel_road = {0},
                  seam_chunk = {0}, border_chunk = {0};
    cross_mid.start_block = 200;
    cross_mid.end_block = 256;
    cross_mid.sample_count = 2;
    cross_mid.samples[0][0] = -14;
    cross_mid.samples[0][1] = 0;
    cross_mid.samples[0][2] = 20;
    cross_mid.samples[1][0] = 14;
    cross_mid.samples[1][1] = 0;
    cross_mid.samples[1][2] = 20;
    CHECK(race_occluder_chunk_crosses(&cross_mid, 0.0f));
    loop_arm.start_block = 300;
    loop_arm.end_block = 356;
    loop_arm.sample_count = 2;
    loop_arm.samples[0][0] = 0;
    loop_arm.samples[0][1] = 20;
    loop_arm.samples[0][2] = 10;
    loop_arm.samples[1][0] = 0;
    loop_arm.samples[1][1] = -2;
    loop_arm.samples[1][2] = 30;
    CHECK(race_occluder_chunk_crosses(&loop_arm, 0.0f));
    high_pass.start_block = 300;
    high_pass.end_block = 356;
    high_pass.sample_count = 2;
    high_pass.samples[0][0] = -15;
    high_pass.samples[0][1] = 20;
    high_pass.samples[0][2] = 20;
    high_pass.samples[1][0] = 15;
    high_pass.samples[1][1] = 20;
    high_pass.samples[1][2] = 20;
    CHECK(!race_occluder_chunk_crosses(&high_pass, 0.0f));
    parallel_road.start_block = 300;
    parallel_road.end_block = 356;
    parallel_road.sample_count = 2;
    parallel_road.samples[0][0] = 15;
    parallel_road.samples[0][1] = 0;
    parallel_road.samples[0][2] = 0;
    parallel_road.samples[1][0] = 15;
    parallel_road.samples[1][1] = 0;
    parallel_road.samples[1][2] = 80;
    CHECK(!race_occluder_chunk_crosses(&parallel_road, 0.0f));
    seam_chunk.start_block = 30;
    seam_chunk.end_block = 86;
    seam_chunk.sample_count = 2;
    seam_chunk.samples[0][0] = 0;
    seam_chunk.samples[0][1] = 0;
    seam_chunk.samples[0][2] = 80;
    seam_chunk.samples[1][0] = 0;
    seam_chunk.samples[1][1] = 0;
    seam_chunk.samples[1][2] = 120;
    CHECK(!race_occluder_chunk_crosses(&seam_chunk, 0.0f));
    border_chunk.start_block = 300;
    border_chunk.end_block = 356;
    border_chunk.sample_count = 2;
    border_chunk.samples[0][0] = -10;
    border_chunk.samples[0][1] = 9.5f;
    border_chunk.samples[0][2] = 20;
    border_chunk.samples[1][0] = 10;
    border_chunk.samples[1][1] = 9.5f;
    border_chunk.samples[1][2] = 20;
    CHECK(!race_occluder_chunk_crosses(&border_chunk, 0.0f));
    CHECK(race_occluder_chunk_crosses(&border_chunk, 3.0f));
    /* End-to-end race_culling_road_chunks_apply: a foreign chunk at index 0
     * intersecting the player's chunk at index 1 right at the car hides while
     * the player chunk stays visible, then re-shows when the car approaches
     * within the ahead window; a drifted block estimate disables hiding. */
    BYTE *f_strip = VirtualAlloc(NULL, 424, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    BYTE *f_custom = VirtualAlloc(NULL, 180, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    BYTE *f_rail = VirtualAlloc(NULL, 132, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    BYTE *p_strip = VirtualAlloc(NULL, 424, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    BYTE *p_custom = VirtualAlloc(NULL, 180, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    BYTE *p_rail = VirtualAlloc(NULL, 132, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    CHECK(f_strip && f_custom && f_rail && p_strip && p_custom && p_rail);
    *(void **)(f_strip + 256) = f_custom;
    *(void **)(f_strip + 268) = f_rail;
    *((BYTE *)f_custom + 20) = 1;
    *((BYTE *)f_rail + 20) = 1;
    *(void **)(p_strip + 256) = p_custom;
    *(void **)(p_strip + 268) = p_rail;
    *((BYTE *)p_custom + 20) = 1;
    *((BYTE *)p_rail + 20) = 1;
    ZeroMemory(&race_culling_road_chunks[0], sizeof(RaceRoadChunk) * 2);
    race_culling_road_chunk_count = 2;
    race_culling_road_chunks[0].strip = f_strip;
    race_culling_road_chunks[0].start_block = 200;
    race_culling_road_chunks[0].end_block = 260;
    race_culling_road_chunks[0].lo[0] = -15;
    race_culling_road_chunks[0].lo[1] = -1;
    race_culling_road_chunks[0].lo[2] = -5;
    race_culling_road_chunks[0].hi[0] = 15;
    race_culling_road_chunks[0].hi[1] = 1;
    race_culling_road_chunks[0].hi[2] = 5;
    race_culling_road_chunks[0].sample_count = 2;
    race_culling_road_chunks[0].samples[0][0] = -15;
    race_culling_road_chunks[0].samples[0][2] = 0;
    race_culling_road_chunks[0].samples[1][0] = 15;
    race_culling_road_chunks[0].samples[1][2] = 0;
    race_culling_road_chunks[1].strip = p_strip;
    race_culling_road_chunks[1].start_block = 0;
    race_culling_road_chunks[1].end_block = 60;
    race_culling_road_chunks[1].lo[0] = -6;
    race_culling_road_chunks[1].lo[1] = -1;
    race_culling_road_chunks[1].lo[2] = -10;
    race_culling_road_chunks[1].hi[0] = 6;
    race_culling_road_chunks[1].hi[1] = 1;
    race_culling_road_chunks[1].hi[2] = 80;
    race_culling_road_chunks[1].sample_count = 2;
    race_culling_road_chunks[1].samples[0][2] = 0;
    race_culling_road_chunks[1].samples[1][2] = 60;
    race_occluder_pos[0] = 0;
    race_occluder_pos[1] = 0;
    race_occluder_pos[2] = 0;
    race_occluder_track_count = 2;
    race_occluder_track[0][0] = 0;
    race_occluder_track[0][1] = 0;
    race_occluder_track[0][2] = -10;
    race_occluder_track[1][0] = 0;
    race_occluder_track[1][1] = 0;
    race_occluder_track[1][2] = 40;
    race_occluder_track_block[0] = 0;
    race_occluder_track_block[1] = 20;
    race_occluder_block = 10;
    race_occluder_chunks = 0;
    race_culling_road_chunks_apply();
    CHECK(race_occluder_chunks == 1);
    CHECK(*((BYTE *)f_custom + 20) == 0 && *((BYTE *)f_rail + 20) == 0);
    CHECK(*((BYTE *)p_custom + 20) == 1 && *((BYTE *)p_rail + 20) == 1);
    /* Approaching the foreign chunk within RACE_CHUNK_PROTECT_AHEAD restores it. */
    race_culling_road_chunks[1].start_block = 150;
    race_culling_road_chunks[1].end_block = 200;
    race_occluder_block = 160;
    prev_show_calls = visual_calls;
    race_culling_road_chunks_apply();
    CHECK(*((BYTE *)f_custom + 20) == 1 && *((BYTE *)f_rail + 20) == 1);
    CHECK(visual_calls == prev_show_calls + 1);
    /* Drifted block (>100 m from player pose) disables hiding. */
    race_culling_road_chunks[1].start_block = 0;
    race_culling_road_chunks[1].end_block = 60;
    race_culling_road_chunks[0].lo[0] = 500;
    race_culling_road_chunks[0].hi[0] = 520;
    race_occluder_block = 220;
    race_culling_road_chunks_apply();
    CHECK(*((BYTE *)f_custom + 20) == 1 && *((BYTE *)p_custom + 20) == 1);
    VirtualFree(f_strip, 0, MEM_RELEASE);
    VirtualFree(f_custom, 0, MEM_RELEASE);
    VirtualFree(f_rail, 0, MEM_RELEASE);
    VirtualFree(p_strip, 0, MEM_RELEASE);
    VirtualFree(p_custom, 0, MEM_RELEASE);
    VirtualFree(p_rail, 0, MEM_RELEASE);
    race_occluder_clear();
    void *marker = (void *)0x1234;
    CHECK(!race_occluder_held(marker, 0));
    race_occluder_hold(marker, 10);
    CHECK(race_occluder_held(marker, 50));
    CHECK(!race_occluder_held(marker, 56));
    race_occluder_prune(200);
    CHECK(race_occluder_held_count == 0);
    CHECK(race_occluder_foreign(strip_hdr, 200.0f));
    CHECK(!race_occluder_foreign(strip_hdr, 120.0f));

    /* At the finish the distance estimate can overshoot the last chunk. Use the
     * nearest chunks, not the four-point straight-line fallback. */
    ZeroMemory(&race_culling_road_chunks[0], sizeof(RaceRoadChunk) * 2);
    race_culling_road_chunk_count = 2;
    race_culling_road_chunks[0].strip = (BYTE *)1;
    race_culling_road_chunks[0].start_block = 0;
    race_culling_road_chunks[0].end_block = 100;
    race_culling_road_chunks[0].sample_count = 1;
    race_culling_road_chunks[0].samples[0][0] = 0;
    race_culling_road_chunks[0].samples[0][1] = 0;
    race_culling_road_chunks[0].samples[0][2] = 10;
    race_culling_road_chunks[1].strip = (BYTE *)1;
    race_culling_road_chunks[1].start_block = 100;
    race_culling_road_chunks[1].end_block = 200;
    race_culling_road_chunks[1].sample_count = 1;
    race_culling_road_chunks[1].samples[0][0] = 0;
    race_culling_road_chunks[1].samples[0][1] = 0;
    race_culling_road_chunks[1].samples[0][2] = 20;
    /* 3D chunk locator picks the player's physical chunk even when the average
     * distance estimate has drifted by 300+ blocks, and ignores a reversed loop. */
    race_occluder_pos[0] = 0;
    race_occluder_pos[1] = 0;
    race_occluder_pos[2] = 12;
    race_occluder_fwd[0] = 0;
    race_occluder_fwd[1] = 0;
    race_occluder_fwd[2] = 1;
    race_culling_road_chunks[0].sample_count = 2;
    race_culling_road_chunks[0].samples[0][0] = 0;
    race_culling_road_chunks[0].samples[0][1] = 0;
    race_culling_road_chunks[0].samples[0][2] = 10;
    race_culling_road_chunks[0].samples[1][0] = 0;
    race_culling_road_chunks[0].samples[1][1] = 0;
    race_culling_road_chunks[0].samples[1][2] = 15;
    race_culling_road_chunks[1].sample_count = 2;
    race_culling_road_chunks[1].samples[0][0] = 0;
    race_culling_road_chunks[1].samples[0][1] = 0;
    race_culling_road_chunks[1].samples[0][2] = 400;
    race_culling_road_chunks[1].samples[1][0] = 0;
    race_culling_road_chunks[1].samples[1][1] = 0;
    race_culling_road_chunks[1].samples[1][2] = 420;
    CHECK(race_occluder_locate_block(450) == 0);
    /* Reset for finish-overshoot fallback test. */
    race_occluder_pos[0] = 0;
    race_occluder_pos[1] = 0;
    race_occluder_pos[2] = 0;
    race_culling_road_chunks[0].sample_count = 1;
    race_culling_road_chunks[0].samples[0][2] = 10;
    race_culling_road_chunks[1].sample_count = 1;
    race_culling_road_chunks[1].samples[0][2] = 20;
    race_occluder_block = 5000;
    race_occluder_build_track();
    CHECK(race_occluder_track_count == 3);
    CHECK(race_occluder_track[0][2] == 0.0f);
    CHECK(race_occluder_track[1][2] == 10.0f);
    CHECK(race_occluder_track[2][2] == 20.0f);
    /* Exact model OBB test: a 60 m wide building whose origin sits 25 m off
     * to the side crosses the road and must hide; a 20 m roadside building
     * whose origin sits 25 m to the side clears the road and must stay visible;
     * a tall tower rising from 60 m below through the road must hide, while a
     * short city block 60 m below must stay visible. */
    race_occluder_pose_valid = TRUE;
    race_occluder_track_count = 2;
    race_occluder_track[0][0] = 0;
    race_occluder_track[0][1] = 0;
    race_occluder_track[0][2] = 0;
    race_occluder_track[1][0] = 0;
    race_occluder_track[1][1] = 0;
    race_occluder_track[1][2] = 100;
    float m_side[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 25, 0, 50};
    float wide_size[3] = {60, 40, 20}, narrow_size[3] = {20, 40, 20}, zero_center[3] = {0, 0, 0};
    CHECK(race_occluder_obb_hit(m_side, wide_size, zero_center, 0.0f));
    CHECK(!race_occluder_obb_hit(m_side, narrow_size, zero_center, 0.0f));
    float m_below[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, -60, 50};
    float tall_size[3] = {20, 140, 20}, tall_center[3] = {0, 70, 0};
    float short_size[3] = {20, 20, 20}, short_center[3] = {0, 10, 0};
    CHECK(race_occluder_obb_hit(m_below, tall_size, tall_center, 0.0f));
    CHECK(!race_occluder_obb_hit(m_below, short_size, short_center, 0.0f));

    /* readable() serves verified committed ranges from a per-frame MRU cache,
     * including a span that crosses two adjacent regions, and reset drops the
     * cached ranges before they could hide an unmapped page. */
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    size_t page = si.dwPageSize;
    BYTE *pair = (BYTE *)VirtualAlloc(NULL, page * 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    CHECK(pair);
    DWORD old_protect;
    CHECK(VirtualProtect(pair + page, page, PAGE_READONLY, &old_protect));
    readable_cache_reset();
    CHECK(readable(pair, page * 2)); /* crosses the two adjacent regions */
    CHECK(readable_cache_count >= 1);
    BYTE *probe = (BYTE *)VirtualAlloc(NULL, page, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    CHECK(probe);
    readable_cache_reset();
    CHECK(readable(probe, page));
    CHECK(VirtualProtect(probe, page, PAGE_NOACCESS, &old_protect));
    CHECK(readable(probe, 1)); /* still served by the current frame's cache */
    readable_cache_reset();
    CHECK(!readable(probe, 1)); /* reset re-queries and sees PAGE_NOACCESS */
    CHECK(VirtualProtect(probe, page, PAGE_READWRITE, &old_protect));
    readable_cache_reset();
    CHECK(readable(probe, 1));
    CHECK(VirtualProtect(probe, page, PAGE_NOACCESS, &old_protect));
    readable_probe_address = probe;
    readable_probe_result = TRUE;
    HANDLE thread = CreateThread(NULL, 0, readable_probe_thread, NULL, 0, NULL);
    CHECK(thread);
    CHECK(WaitForSingleObject(thread, 5000) == WAIT_OBJECT_0);
    CloseHandle(thread);
    CHECK(!readable_probe_result); /* other threads never use the cache */
    CHECK(VirtualFree(probe, 0, MEM_RELEASE));
    CHECK(VirtualFree(pair, 0, MEM_RELEASE));

    /* The O(total_tris) bucketing must reproduce the old per-chunk scan for
     * vertex ranges, triangle counts/order and the reversed backfaces. */
    enum { CHUNK_TRIS = 4000 };
    static int chunk_tris[CHUNK_TRIS * 3];
    unsigned seed = 123456789u;
    for (unsigned t = 0; t < CHUNK_TRIS; t++) {
        seed = seed * 1664525u + 1013904223u;
        int a = (int)(seed % 6000u);
        seed = seed * 1664525u + 1013904223u;
        int b = (int)(seed % 6000u);
        seed = seed * 1664525u + 1013904223u;
        int c = (int)(seed % 6000u);
        if (t % 97 == 0) {
            a = 0;
            b = 0;
            c = 0;
        } else if (t % 97 == 1) {
            a = 511;
            b = 512;
            c = 543;
        } else if (t % 97 == 2) {
            a = 544;
            b = 600;
            c = 640;
        } else if (t % 97 == 3) {
            a = 5999;
            b = 5999;
            c = 5999;
        } else if (t % 97 == 4) {
            a = 0;
            b = 3000;
            c = 5999;
        }
        chunk_tris[t * 3 + 0] = a;
        chunk_tris[t * 3 + 1] = b;
        chunk_tris[t * 3 + 2] = c;
    }
    for (int config = 0; config < 2; config++) {
        int vertex_start = config ? 100 : 0;
        unsigned used = 6000, vertex_end = 6000;
        unsigned ext_start[RACE_ROAD_CHUNK_MAX], ext_end[RACE_ROAD_CHUNK_MAX];
        unsigned chunks = race_road_chunk_bounds(vertex_start, (int)vertex_end, used,
                                                 RACE_ROAD_CHUNK_MAX, ext_start, ext_end);
        CHECK(chunks > 2);
        /* The arithmetic span must match an exhaustive chunk scan. */
        for (unsigned t = 0; t < CHUNK_TRIS; t++) {
            const int *tri = chunk_tris + (size_t)t * 3;
            int lo = tri[0], hi = tri[0];
            if (tri[1] < lo)
                lo = tri[1];
            if (tri[1] > hi)
                hi = tri[1];
            if (tri[2] < lo)
                lo = tri[2];
            if (tri[2] > hi)
                hi = tri[2];
            unsigned expected[8], ecount = 0;
            for (unsigned j = 0; j < chunks; j++)
                if (lo >= (int)ext_start[j] && hi < (int)ext_end[j]) {
                    if (ecount < 8)
                        expected[ecount] = j;
                    ecount++;
                }
            CHECK(ecount <= 2);
            unsigned got[2];
            unsigned gcount =
                race_road_chunk_span(vertex_start, lo, hi, chunks, ext_start, ext_end, got);
            CHECK(gcount == ecount);
            for (unsigned n = 0; n < gcount; n++)
                CHECK(got[n] == expected[n]);
        }
        /* Bucketing must reproduce the original per-chunk triangle lists. */
        unsigned counts[RACE_ROAD_CHUNK_MAX], offsets[RACE_ROAD_CHUNK_MAX],
            cursor[RACE_ROAD_CHUNK_MAX];
        unsigned total =
            race_road_chunk_count_triangles(vertex_start, chunks, ext_start, ext_end,
                                            (const BYTE *)chunk_tris, CHUNK_TRIS, counts, offsets);
        unsigned *bucket = total
                               ? (unsigned *)VirtualAlloc(NULL, (size_t)total * sizeof(unsigned),
                                                          MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)
                               : NULL;
        CHECK(!total || bucket);
        if (total)
            race_road_chunk_fill_triangles(vertex_start, chunks, ext_start, ext_end,
                                           (const BYTE *)chunk_tris, CHUNK_TRIS, offsets, cursor,
                                           bucket);
        unsigned ref_counts[RACE_ROAD_CHUNK_MAX], ref_offsets[RACE_ROAD_CHUNK_MAX], ref_total = 0;
        unsigned *ref = (unsigned *)VirtualAlloc(NULL, (size_t)CHUNK_TRIS * 2 * sizeof(unsigned),
                                                 MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        CHECK(ref);
        for (unsigned j = 0; j < chunks; j++) {
            ref_offsets[j] = ref_total;
            ref_counts[j] = reference_chunk_triangles(chunk_tris, CHUNK_TRIS, ext_start[j],
                                                      ext_end[j], ref + ref_total);
            ref_total += ref_counts[j];
        }
        CHECK(total == ref_total);
        for (unsigned j = 0; j < chunks; j++) {
            CHECK(counts[j] == ref_counts[j]);
            for (unsigned n = 0; n < counts[j]; n++) {
                unsigned t = bucket[offsets[j] + n];
                CHECK(t == ref[ref_offsets[j] + n]);
                const int *tri = chunk_tris + (size_t)t * 3;
                int a = tri[0] - (int)ext_start[j], b = tri[1] - (int)ext_start[j],
                    c = tri[2] - (int)ext_start[j];
                CHECK(a >= 0 && b >= 0 && c >= 0 && (unsigned)tri[0] < ext_end[j] &&
                      (unsigned)tri[1] < ext_end[j] && (unsigned)tri[2] < ext_end[j]);
            }
        }
        VirtualFree(ref, 0, MEM_RELEASE);
        if (bucket)
            VirtualFree(bucket, 0, MEM_RELEASE);
    }

    puts("PASS: broken props clear and the release window follows retention");
    return 0;
}
