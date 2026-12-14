/* Part of race_culling.h: road mesh chunk splitting, close/far crossing culling and prewarm. */
/* Chunk extents and triangle bucketing for the road split. The extended
 * chunk is chunk_verts+overlap wide, less than twice the stride, so a
 * triangle can only fall inside the one or two adjacent chunks whose
 * [ext_start, ext_end) contains [lo, hi]. This replaces the per-chunk scan
 * over every triangle with two linear passes over the triangle list. */
static unsigned race_road_chunk_bounds(int vertex_start, int vertex_end, unsigned used,
                                       unsigned limit, unsigned *ext_start, unsigned *ext_end) {
    unsigned chunks = 0;
    if (limit > RACE_ROAD_CHUNK_MAX)
        limit = RACE_ROAD_CHUNK_MAX;
    for (unsigned start = (unsigned)vertex_start; start < (unsigned)vertex_end && chunks < limit;
         start += RACE_ROAD_CHUNK_STRIDE) {
        unsigned end = start + RACE_ROAD_CHUNK_VERTS;
        if (end > (unsigned)vertex_end)
            end = (unsigned)vertex_end;
        unsigned begin = start > RACE_ROAD_CHUNK_OVERLAP ? start - RACE_ROAD_CHUNK_OVERLAP : 0;
        unsigned finish = end + RACE_ROAD_CHUNK_OVERLAP;
        if (finish > used)
            finish = used;
        ext_start[chunks] = begin;
        ext_end[chunks] = finish;
        chunks++;
    }
    return chunks;
}
static unsigned race_road_chunk_span(int vertex_start, int lo, int hi, unsigned chunks,
                                     const unsigned *ext_start, const unsigned *ext_end,
                                     unsigned out[2]) {
    if (lo < 0 || !chunks)
        return 0;
    long long offset = (long long)lo + (long long)RACE_ROAD_CHUNK_OVERLAP - (long long)vertex_start;
    long long last = offset <= 0 ? 0 : offset / (long long)RACE_ROAD_CHUNK_STRIDE;
    if (last > (long long)chunks - 1)
        last = (long long)chunks - 1;
    unsigned found = 0;
    for (long long chunk = last - 1; chunk <= last; chunk++) {
        if (chunk < 0 || chunk >= (long long)chunks)
            continue;
        if (lo >= (int)ext_start[chunk] && hi < (int)ext_end[chunk])
            out[found++] = (unsigned)chunk;
    }
    return found;
}
static unsigned race_road_chunk_count_triangles(int vertex_start, unsigned chunks,
                                                const unsigned *ext_start, const unsigned *ext_end,
                                                const BYTE *ctb, unsigned total_tris,
                                                unsigned *counts, unsigned *offsets) {
    for (unsigned n = 0; n < chunks; n++)
        counts[n] = 0;
    for (unsigned t = 0; t < total_tris; t++) {
        const int *tri = (const int *)(ctb + (size_t)t * 12);
        int lo = tri[0], hi = tri[0];
        if (tri[1] < lo)
            lo = tri[1];
        if (tri[1] > hi)
            hi = tri[1];
        if (tri[2] < lo)
            lo = tri[2];
        if (tri[2] > hi)
            hi = tri[2];
        unsigned hit[2];
        unsigned found =
            race_road_chunk_span(vertex_start, lo, hi, chunks, ext_start, ext_end, hit);
        for (unsigned n = 0; n < found; n++)
            counts[hit[n]]++;
    }
    unsigned total = 0;
    for (unsigned n = 0; n < chunks; n++) {
        offsets[n] = total;
        total += counts[n];
    }
    return total;
}
static void race_road_chunk_fill_triangles(int vertex_start, unsigned chunks,
                                           const unsigned *ext_start, const unsigned *ext_end,
                                           const BYTE *ctb, unsigned total_tris,
                                           const unsigned *offsets, unsigned *cursor,
                                           unsigned *bucket) {
    memcpy(cursor, offsets, chunks * sizeof(unsigned));
    for (unsigned t = 0; t < total_tris; t++) {
        const int *tri = (const int *)(ctb + (size_t)t * 12);
        int lo = tri[0], hi = tri[0];
        if (tri[1] < lo)
            lo = tri[1];
        if (tri[1] > hi)
            hi = tri[1];
        if (tri[2] < lo)
            lo = tri[2];
        if (tri[2] > hi)
            hi = tri[2];
        unsigned hit[2];
        unsigned found =
            race_road_chunk_span(vertex_start, lo, hi, chunks, ext_start, ext_end, hit);
        for (unsigned n = 0; n < found; n++)
            bucket[cursor[hit[n]]++] = t;
    }
}
static void race_culling_road_chunks_split(BYTE *base, BYTE *main, BYTE *capture_custom,
                                           int vertex_start, int vertex_end, int master_total,
                                           void *node) {
    (void)base;
    if (!race_culling_strip_ctor || !capture_custom || master_total <= 0)
        return;
    BYTE *main_custom = *(BYTE **)(main + 256);
    if (!main_custom || !readable(main_custom, 180)) {
        log_line("Road chunks skipped: live road visual is not readable.");
        return;
    }
    BYTE *cvb = *(BYTE **)(capture_custom + 156), *cve = *(BYTE **)(capture_custom + 160);
    BYTE *ctb = *(BYTE **)(capture_custom + 168), *cte = *(BYTE **)(capture_custom + 172);
    if (!cvb || !cve || cve < cvb || !ctb || !cte || cte < ctb) {
        log_line("Road chunks skipped: capture mesh is not readable.");
        return;
    }
    unsigned total_verts = (unsigned)((cve - cvb) / 40);
    unsigned used = (unsigned)master_total * 9;
    if (used > total_verts)
        used = total_verts;
    unsigned total_tris = (unsigned)((cte - ctb) / 12);
    if (vertex_start < 0)
        vertex_start = 0;
    if (vertex_end > (int)used)
        vertex_end = (int)used;
    if (vertex_start >= vertex_end)
        return;
    unsigned ext_start[RACE_ROAD_CHUNK_MAX], ext_end[RACE_ROAD_CHUNK_MAX];
    unsigned counts[RACE_ROAD_CHUNK_MAX], offsets[RACE_ROAD_CHUNK_MAX], cursor[RACE_ROAD_CHUNK_MAX];
    unsigned chunks = race_road_chunk_bounds(vertex_start, vertex_end, used,
                                             RACE_ROAD_CHUNK_MAX - race_culling_road_chunk_count,
                                             ext_start, ext_end);
    unsigned *bucket = NULL;
    if (chunks) {
        unsigned total = race_road_chunk_count_triangles(vertex_start, chunks, ext_start, ext_end,
                                                         ctb, total_tris, counts, offsets);
        if (total) {
            bucket = (unsigned *)VirtualAlloc(NULL, (size_t)total * sizeof(unsigned),
                                              MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (bucket)
                race_road_chunk_fill_triangles(vertex_start, chunks, ext_start, ext_end, ctb,
                                               total_tris, offsets, cursor, bucket);
            else {
                log_line("Road chunks skipped: triangle index allocation failed.");
                chunks = 0;
            }
        }
    }
    unsigned added = 0;
    for (unsigned j = 0; j < chunks; j++) {
        unsigned nt = counts[j];
        if (!nt)
            continue;
        unsigned chunk_start = ext_start[j], chunk_end = ext_end[j];
        BYTE *extra = (BYTE *)VirtualAlloc(NULL, 424, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!extra)
            break;
        if (!race_culling_strip_ctor(extra, 0))
            continue;
        void *body = *(void **)(extra + 264);
        if (body && race_culling_set_collision)
            race_culling_set_collision(body, 0);
        /* Position this chunk's rail/sign visuals over its block range. */
        memcpy(extra + 64, main + 64, 72);
        memcpy(extra + 136, main + 136, 12);
        memcpy(extra + 216, main + 216, 16);
        int start_block = (int)(chunk_start / 9);
        int end_block = (int)(chunk_end / 9);
        *((int *)(extra + 56)) = start_block;
        *((int *)(extra + 48)) = 0;
        float chunk_progress = master_total > 0 ? (float)end_block / (float)master_total : 0.0f;
        if (chunk_progress > 1.0f)
            chunk_progress = 1.0f;
        race_culling_strip_tick(extra, 1, 0, chunk_progress, node);
        BYTE *custom = *(BYTE **)(extra + 256);
        if (!custom || !readable(custom, 180))
            continue;
        memcpy(custom + 32, main_custom + 32, 16);
        if (readable(main_custom + 152, 4))
            *(DWORD *)(custom + 152) = *(DWORD *)(main_custom + 152);
        unsigned vcount = chunk_end - chunk_start;
        BYTE *vbuf = race_culling_operator_new
                         ? (BYTE *)race_culling_operator_new((size_t)vcount * 40)
                         : NULL;
        BYTE *tbuf = race_culling_operator_new
                         ? (BYTE *)race_culling_operator_new((size_t)nt * 2 * 12)
                         : NULL;
        if (!vbuf || !tbuf)
            continue;
        memcpy(vbuf, cvb + (size_t)chunk_start * 40, (size_t)vcount * 40);
        unsigned k = 0;
        for (unsigned q = 0; q < nt; q++) {
            unsigned t = bucket[offsets[j] + q];
            int *tri = (int *)(ctb + (size_t)t * 12);
            int a = tri[0], b = tri[1], c = tri[2];
            /* Keep the original face and add the reversed one so the chunk is
             * visible from below (the source road mesh is single-sided). */
            int *dst = (int *)(tbuf + (size_t)(k * 2) * 12);
            dst[0] = a - (int)chunk_start;
            dst[1] = b - (int)chunk_start;
            dst[2] = c - (int)chunk_start;
            dst = (int *)(tbuf + (size_t)(k * 2 + 1) * 12);
            dst[0] = a - (int)chunk_start;
            dst[1] = c - (int)chunk_start;
            dst[2] = b - (int)chunk_start;
            k++;
        }
        *(BYTE **)(custom + 156) = vbuf;
        *(BYTE **)(custom + 160) = vbuf + (size_t)vcount * 40;
        *(BYTE **)(custom + 164) = vbuf + (size_t)vcount * 40;
        *(BYTE **)(custom + 168) = tbuf;
        *(BYTE **)(custom + 172) = tbuf + (size_t)nt * 2 * 12;
        *(BYTE **)(custom + 176) = tbuf + (size_t)nt * 2 * 12;
        if (race_culling_context_dirty) {
            BOOL have_next = readable(custom + 12, 4);
            DWORD next = have_next ? *(DWORD *)(custom + 12) : 0;
            if (have_next)
                *(DWORD *)(custom + 12) = 0;
            race_culling_context_dirty(custom);
            if (have_next)
                *(DWORD *)(custom + 12) = next;
        }
        race_culling_force_custom(extra, 1);
        RaceRoadChunk *chunk = &race_culling_road_chunks[race_culling_road_chunk_count];
        chunk->strip = extra;
        chunk->start_block = start_block;
        chunk->end_block = end_block;
        chunk->lo[0] = chunk->lo[1] = chunk->lo[2] = 1e30f;
        chunk->hi[0] = chunk->hi[1] = chunk->hi[2] = -1e30f;
        for (unsigned vi = 0; vi < vcount; vi++) {
            float *v = (float *)(vbuf + (size_t)vi * 40);
            for (int k = 0; k < 3; k++) {
                if (v[k] < chunk->lo[k])
                    chunk->lo[k] = v[k];
                if (v[k] > chunk->hi[k])
                    chunk->hi[k] = v[k];
            }
        }
        /* Keep a few centre-line samples per chunk. The chunk AABB is too
         * coarse to tell a crossing from a parallel track; these samples are
         * used by the occluder test. */
        unsigned groups = vcount < RACE_ROAD_CHUNK_SAMPLES ? vcount : RACE_ROAD_CHUNK_SAMPLES;
        chunk->sample_count = groups;
        for (unsigned g = 0; g < groups; g++) {
            unsigned a = (unsigned)((size_t)g * vcount / groups),
                     b = (unsigned)((size_t)(g + 1) * vcount / groups);
            float sum[3] = {0.0f, 0.0f, 0.0f};
            for (unsigned vi = a; vi < b; vi++) {
                float *v = (float *)(vbuf + (size_t)vi * 40);
                sum[0] += v[0];
                sum[1] += v[1];
                sum[2] += v[2];
            }
            unsigned n = b > a ? b - a : 1;
            chunk->samples[g][0] = sum[0] / (float)n;
            chunk->samples[g][1] = sum[1] / (float)n;
            chunk->samples[g][2] = sum[2] / (float)n;
        }
        char detail[200];
        snprintf(detail, sizeof(detail), "Road chunk %u exact verts=%u..%u tris=%u cursor=%d.",
                 race_culling_road_chunk_count, chunk_start, chunk_end, nt * 2,
                 extra ? *((int *)(extra + 56)) : 0);
        log_line(detail);
        race_culling_road_chunk_count++;
        added++;
    }
    if (bucket)
        VirtualFree(bucket, 0, MEM_RELEASE);
    char detail[180];
    snprintf(detail, sizeof(detail),
             "Road chunks built: range=%d..%d total_blocks=%d added=%u all=%u.", vertex_start,
             vertex_end, master_total, added, race_culling_road_chunk_count);
    log_line(detail);
}
/* A captured chunk can contain zero padding vertices. A zero sample would
 * sit at the world origin and poison every distance/interpolation test, so
 * never let one into the occluder polyline. */
static BOOL race_occluder_sample_valid(const float *p) {
    if (!p)
        return FALSE;
    if (!isfinite(p[0]) || !isfinite(p[1]) || !isfinite(p[2]))
        return FALSE;
    return fabsf(p[0]) + fabsf(p[1]) + fabsf(p[2]) > 0.01f;
}
/* The road segment immediately under and just ahead of the car must never be
 * hidden. With 3D-matched occluder_block, a narrow block window around the
 * player protects the drivable surface without sparing close crossing loops. */
static BOOL race_chunk_near_player(const RaceRoadChunk *chunk, int block) {
    return chunk && block >= 0 && chunk->end_block > block - RACE_CHUNK_PROTECT_BEHIND &&
           chunk->start_block < block + RACE_CHUNK_PROTECT_AHEAD;
}
/* Hide any non-protected crossing chunk within 600 m, including close-range
 * intersections right in front of the car. */
static BOOL race_chunk_should_hide(const RaceRoadChunk *chunk, int block, float distance,
                                   BOOL crosses) {
    if (!chunk || block < 0 || !crosses || race_chunk_near_player(chunk, block))
        return FALSE;
    return distance < 600.0f;
}
static void race_culling_road_chunks_apply(void) {
    /* Hiding a chunk that is actually part of the player's road removes the
     * surface under the car. Gate on both block containment and physical
     * proximity to the player pose before hiding any crossing chunks. */
    BOOL gate = race_hide_foreign_road && race_hide_occluders && race_occluder_pose_valid &&
                race_occluder_block >= 0;
    BOOL current_near = FALSE;
    if (gate)
        for (unsigned i = 0; i < race_culling_road_chunk_count; i++) {
            RaceRoadChunk *chunk = &race_culling_road_chunks[i];
            if (!chunk->strip)
                continue;
            if (race_occluder_block >= chunk->start_block &&
                race_occluder_block < chunk->end_block &&
                race_occluder_bbox_distance(chunk) < 100.0f) {
                current_near = TRUE;
                break;
            }
        }
    if (!current_near)
        gate = FALSE;
    for (unsigned i = 0; i < race_culling_road_chunk_count; i++) {
        RaceRoadChunk *chunk = &race_culling_road_chunks[i];
        if (!chunk->strip)
            continue;
        BOOL hide = FALSE;
        if (gate) {
            float distance = race_occluder_bbox_distance(chunk);
            BOOL crosses = FALSE;
            if (!race_chunk_near_player(chunk, race_occluder_block) && distance < 600.0f &&
                chunk->sample_count) {
                BYTE *custom =
                    readable(chunk->strip + 256, 4) ? *(BYTE **)(chunk->strip + 256) : NULL;
                float pad =
                    custom && readable(custom, 180) && ((const RrSceneVisual *)custom)->visible == 0
                        ? 3.0f
                        : 0.0f;
                crosses = race_occluder_chunk_crosses(chunk, pad);
            }
            if (race_chunk_should_hide(chunk, race_occluder_block, distance, crosses))
                hide = TRUE;
        }
        if (hide)
            race_occluder_chunks++;
        race_culling_force_custom(chunk->strip, hide ? 0 : 1);
    }
}

/* A chunk owns its mesh buffers but not a game object, so hide it and return
 * the two large allocations when the race manager changes. Leaving them made
 * every prewarm leak the previous track's road chunks. */
static void race_culling_road_chunk_release(RaceRoadChunk *chunk) {
    BYTE *strip = chunk ? chunk->strip : NULL;
    if (chunk)
        chunk->strip = NULL;
    if (!strip || !readable(strip, 424))
        return;
    BYTE *custom = *(BYTE **)(strip + 256);
    if (!custom || !readable(custom, 180))
        return;
    ((RrSceneVisual *)custom)->visible = 0;
    BYTE *vertices = *(BYTE **)(custom + 156), *triangles = *(BYTE **)(custom + 168);
    *(BYTE **)(custom + 156) = NULL;
    *(BYTE **)(custom + 160) = NULL;
    *(BYTE **)(custom + 164) = NULL;
    *(BYTE **)(custom + 168) = NULL;
    *(BYTE **)(custom + 172) = NULL;
    *(BYTE **)(custom + 176) = NULL;
    if (race_culling_operator_delete) {
        if (vertices)
            race_culling_operator_delete(vertices);
        if (triangles)
            race_culling_operator_delete(triangles);
    }
}

static void race_culling_prewarm(BYTE *base) {
    if (!race_culling_enabled || !race_track_pool_relocated || !race_culling_strip_tick ||
        !race_culling_back_node || !readable(base + 0x7dce7c, 4))
        return;
    void *manager = *(void **)(base + 0x7dce7c);
    if (!readable(manager, 2728))
        return;
    void **begin = *(void ***)((BYTE *)manager + 2720), **end = *(void ***)((BYTE *)manager + 2724);
    if (!begin || !end || end < begin ||
        (size_t)((BYTE *)end - (BYTE *)begin) > 256 * sizeof(void *))
        return;
    /* The track manager is a singleton reused by the menu preview and the
     * race, so the manager pointer alone is not enough: a short preview track
     * would leave its 720-block chunks in place for a 5000-block race. Each
     * gaTrackManager.load creates new gaTrackStrip objects, so key the cache on
     * the live type-0 strip too. */
    BYTE *road = NULL;
    for (void **item = begin; item < end; item++) {
        BYTE *strip = (BYTE *)*item;
        if (readable(strip, 424) && *((int *)(strip + 212)) == 0) {
            road = strip;
            break;
        }
    }
    /* A short preview can reuse the same strip object, so also key on the
     * generated track length; the full race regenerates a longer track. */
    float track_len = 0.0f;
    if (readable(base + 0x7dc750, 4)) {
        BYTE *gen = *(BYTE **)(base + 0x7dc750);
        if (gen && readable(gen, 288))
            track_len = *((float *)(gen + 280));
    }
    float delta = track_len - race_culling_prewarm_track_len;
    if (delta < 0.0f)
        delta = -delta;
    BOOL same_length =
        !(track_len > 0.001f && race_culling_prewarm_track_len > 0.001f) || delta < 0.5f;
    if (!road ||
        (manager == race_culling_prewarm_done && road == race_culling_prewarm_road && same_length))
        return;
    race_track_block_total = 0;
    if (!readable(base + 0x7d5930, 4))
        return;
    void *players = *(void **)(base + 0x7d5930);
    if (!readable(players, 52))
        return;
    void *list = *(void **)((BYTE *)players + 48);
    if (!readable(list, 4))
        return;
    void *local = *(void **)list;
    if (!readable(local, 8))
        return;
    void *tracker = *(void **)((BYTE *)local + 4);
    if (!readable(tracker, 124))
        return;
    void *node = race_culling_back_node(tracker, NULL, NULL);
    if (!node)
        return;

    unsigned small = 0;
    for (void **item = begin; item < end; item++) {
        BYTE *strip = (BYTE *)*item;
        if (!readable(strip, 424))
            continue;
        int type = *((int *)(strip + 212));
        if (type != 8 && type != 9)
            continue;
        void **pool_begin = *(void ***)(strip + 164), **pool_end = *(void ***)(strip + 168);
        unsigned pool = pool_begin && pool_end && pool_end >= pool_begin
                            ? (unsigned)(pool_end - pool_begin)
                            : 0;
        if (pool < (unsigned)race_retention_pool)
            small++;
    }
    if (small) {
        char detail[160];
        snprintf(detail, sizeof(detail),
                 "Track prewarm skipped: %u large strips still have a small pool.", small);
        log_line(detail);
        return;
    }
    if (race_culling_road_chunk_count) {
        for (unsigned i = 0; i < race_culling_road_chunk_count; i++)
            race_culling_road_chunk_release(&race_culling_road_chunks[i]);
        char detail[160];
        snprintf(detail, sizeof(detail), "Track prewarm reset: released %u chunks for a new track.",
                 race_culling_road_chunk_count);
        log_line(detail);
        race_culling_road_chunk_count = 0;
    }
    race_occluder_clear();

    float total = ((const RrTrackTracker *)tracker)->track_length,
          position = ((const RrTrackTracker *)tracker)->distance;
    float current = total > 0.01f ? position / total : 0.0f;
    if (!(current >= 0.0f && current <= 1.0f))
        current = 0.0f;
    /* The road chunks replace the live road mesh, so the capture must cover
     * the whole track at every tier. The tier governs how much stays loaded,
     * not how much road exists. */
    const int steps = 100;
    const float max_progress = 1.0f;
    if (current > max_progress)
        current = max_progress;
    unsigned strips = 0;
    BYTE *main_road = NULL;
    int main_cursor = 0;
    for (void **item = begin; item < end; item++) {
        BYTE *strip = (BYTE *)*item;
        if (!readable(strip, 424))
            continue;
        int type = *((int *)(strip + 212));
        if (type == 0) {
            /* Do not sweep the live road strip; its current window is the
             * near-camera surface that must stay intact. */
            main_road = strip;
            main_cursor = *((int *)(strip + 56));
            strips++;
            continue;
        }
        if (type == 6 || type == 10) {
            /* Scrolling sign rails, score zones and special blocks stay vanilla. */
            strips++;
            continue;
        }
        /* Never sweep a live strip across the track. Every strip keeps its
         * spawn cursor, and the cursor only advances: a full-track sweep leaves
         * it at the end, so walls, chevrons and score-zone edge meshes stay
         * built at the far end while the car drives through an empty track.
         * Only the throwaway capture strip below is swept to build the road
         * chunks. Live strips spawn naturally with the car, and photo mode
         * advances them with the camera. */
        race_culling_strip_tick(strip, 1, 0, current, node);
        BYTE *custom = *(BYTE **)(strip + 256);
        if (race_culling_context_dirty && custom && readable(custom, 180)) {
            BOOL have_next = readable(custom + 12, 4);
            DWORD next = have_next ? *(DWORD *)(custom + 12) : 0;
            if (have_next)
                *(DWORD *)(custom + 12) = 0;
            race_culling_context_dirty(custom);
            if (have_next)
                *(DWORD *)(custom + 12) = next;
        }
        strips++;
    }

    int master_total = 0;
    BYTE *capture_custom = NULL;
    if (main_road && race_culling_strip_ctor) {
        BYTE *capture = (BYTE *)VirtualAlloc(NULL, 424, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (capture && race_culling_strip_ctor(capture, 0)) {
            memcpy(capture + 64, main_road + 64, 72);
            memcpy(capture + 136, main_road + 136, 12);
            memcpy(capture + 216, main_road + 216, 16);
            *((int *)(capture + 56)) = 0;
            *((int *)(capture + 48)) = 0;
            void *body = *(void **)(capture + 264);
            if (body && race_culling_set_collision)
                race_culling_set_collision(body, 0);
            capture_custom = *(BYTE **)(capture + 256);
            if (capture_custom && readable(capture_custom, 180)) {
                const unsigned cap = RACE_CAPTURE_VERTEX_CAP;
                if (race_capture_vertex_capacity < cap) {
                    if (race_capture_vertices && race_culling_operator_delete)
                        race_culling_operator_delete(race_capture_vertices);
                    race_capture_vertices =
                        race_culling_operator_new
                            ? (BYTE *)race_culling_operator_new((size_t)cap * 40)
                            : NULL;
                    race_capture_vertex_capacity = race_capture_vertices ? cap : 0;
                }
                BYTE *vbig = race_capture_vertices;
                if (vbig) {
                    *(BYTE **)(capture_custom + 156) = vbig;
                    *(BYTE **)(capture_custom + 160) = vbig + (size_t)cap * 40;
                    *(BYTE **)(capture_custom + 164) = vbig + (size_t)cap * 40;
                }
            }
            for (int step = 0; step <= steps; step++)
                race_culling_strip_tick(capture, 1, 0, (float)step / (float)steps * max_progress,
                                        node);
            master_total = *((int *)(capture + 56));
            race_track_block_total = master_total;
            if (master_total > 0 && track_len > 0.1f)
                race_culling_block_distance = track_len / (float)master_total;
            if (race_retention_tier > 0) {
                float release = (float)race_window_behind * race_culling_block_distance;
                if (release < 120.0f)
                    release = 120.0f;
                race_culling_release_window = release;
                if (race_culling_widen_behind(base, (double)release)) {
                    char release_line[160];
                    snprintf(release_line, sizeof(release_line),
                             "Retention release window: %.1f world units.", release);
                    log_line(release_line);
                }
            }
            if (master_total > 0 && (unsigned)master_total * 9 > race_capture_vertex_capacity) {
                char detail[180];
                snprintf(detail, sizeof(detail),
                         "Road capture truncated: need=%u cap=%u; the road mesh wrapped.",
                         (unsigned)master_total * 9, race_capture_vertex_capacity);
                log_line(detail);
            }
            if (capture_custom && readable(capture_custom, 180))
                ((RrSceneVisual *)capture_custom)->visible = 0;
            for (int off = 268; off <= 300; off += 32) {
                for (int i = 0; i < 8; i++) {
                    void *visual = *(void **)(capture + off + i * 4);
                    if (visual && readable(visual, 132))
                        ((RrSceneVisual *)visual)->visible = 0;
                }
            }
            char detail[180];
            snprintf(detail, sizeof(detail),
                     "Road capture: total_blocks=%d main_cursor=%d verts=%u cap=%u.", master_total,
                     main_cursor, master_total > 0 ? (unsigned)master_total * 9 : 0,
                     race_capture_vertex_capacity);
            log_line(detail);
        }
    }
    if (main_road && master_total > 0 && capture_custom) {
        /* Cover the whole road, including the pre-start blocks. The old split
         * skipped [0, main_cursor*9], assuming the live strip covered it, so
         * retention only began at the race start line. Hide the live road mesh
         * once the chunks exist so the two surfaces do not overlap. */
        race_culling_road_chunks_split(base, main_road, capture_custom, 0, master_total * 9,
                                       master_total, node);
        race_culling_force_custom(main_road, 0);
    } else {
        log_line("Track prewarm deferred: road data is not ready.");
        return;
    }
    race_culling_prewarm_done = manager;
    race_culling_prewarm_road = main_road;
    race_culling_prewarm_track_len = track_len;
    char line[280];
    snprintf(line, sizeof(line),
             "Track prewarm: manager=%p road=%p track_len=%.1f strips=%u progress=%.4f "
             "main_cursor=%d total=%d chunks=%u.",
             manager, main_road, track_len, strips, current, main_cursor, master_total,
             race_culling_road_chunk_count);
    log_line(line);
}
