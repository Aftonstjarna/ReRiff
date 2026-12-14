/* Part of race_culling.h: occluder polyline tracking, segment/OBB intersection and building
 * culling. */
/* A point is on the road when its horizontal distance to a sample of the
 * current track is within half the road width plus the object radius. The
 * samples come from the captured road mesh, so a parallel section or a
 * roadside building does not match; only geometry that crosses the road does.
 * `pad` is a hysteresis margin for objects that are already hidden. */
/* Closest-distance check between two 3D road centerline segments in scaled
 * horizontal/vertical corridor units (Ericson, Real-Time Collision Detection,
 * section 5.1.9), then verified against real-space horizontal radius and
 * vertical clearance. */
static BOOL race_occluder_segment_hit(const float *p0, const float *p1, const float *q0,
                                      const float *q1, float limit, float vertical) {
    if (!p0 || !p1 || !q0 || !q1 || limit <= 0.0f || vertical <= 0.0f)
        return FALSE;
    float inv_h = 1.0f / limit, inv_v = 1.0f / vertical;
    float d1[3] = {(p1[0] - p0[0]) * inv_h, (p1[1] - p0[1]) * inv_v, (p1[2] - p0[2]) * inv_h};
    float d2[3] = {(q1[0] - q0[0]) * inv_h, (q1[1] - q0[1]) * inv_v, (q1[2] - q0[2]) * inv_h};
    float r[3] = {(p0[0] - q0[0]) * inv_h, (p0[1] - q0[1]) * inv_v, (p0[2] - q0[2]) * inv_h};
    float a = d1[0] * d1[0] + d1[1] * d1[1] + d1[2] * d1[2];
    float e = d2[0] * d2[0] + d2[1] * d2[1] + d2[2] * d2[2];
    float f = d2[0] * r[0] + d2[1] * r[1] + d2[2] * r[2];
    float s = 0.0f, t = 0.0f;
    if (a <= 1e-6f && e <= 1e-6f) {
        s = t = 0.0f;
    } else if (a <= 1e-6f) {
        s = 0.0f;
        t = f / e;
        if (t < 0.0f)
            t = 0.0f;
        else if (t > 1.0f)
            t = 1.0f;
    } else {
        float c = d1[0] * r[0] + d1[1] * r[1] + d1[2] * r[2];
        if (e <= 1e-6f) {
            t = 0.0f;
            s = -c / a;
            if (s < 0.0f)
                s = 0.0f;
            else if (s > 1.0f)
                s = 1.0f;
        } else {
            float b = d1[0] * d2[0] + d1[1] * d2[1] + d1[2] * d2[2];
            float denom = a * e - b * b;
            if (denom > 1e-6f) {
                s = (b * f - c * e) / denom;
                if (s < 0.0f)
                    s = 0.0f;
                else if (s > 1.0f)
                    s = 1.0f;
            } else {
                s = 0.0f;
            }
            t = (b * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = -c / a;
                if (s < 0.0f)
                    s = 0.0f;
                else if (s > 1.0f)
                    s = 1.0f;
            } else if (t > 1.0f) {
                t = 1.0f;
                s = (b - c) / a;
                if (s < 0.0f)
                    s = 0.0f;
                else if (s > 1.0f)
                    s = 1.0f;
            }
        }
    }
    float ox = (p0[0] + (p1[0] - p0[0]) * s) - (q0[0] + (q1[0] - q0[0]) * t);
    float oy = (p0[1] + (p1[1] - p0[1]) * s) - (q0[1] + (q1[1] - q0[1]) * t);
    float oz = (p0[2] + (p1[2] - p0[2]) * s) - (q0[2] + (q1[2] - q0[2]) * t);
    return fabsf(oy) <= vertical && (ox * ox + oz * oz) <= limit * limit;
}

/* Test consecutive centerline segments of a foreign chunk against the player's
 * current road polyline, skipping segments adjacent to the chunk's own block
 * span so continuous track seams can never self-intersect. */
static BOOL race_occluder_chunk_crosses(const RaceRoadChunk *chunk, float pad) {
    if (!race_hide_occluders || !race_occluder_pose_valid || !chunk || !chunk->sample_count ||
        !race_occluder_track_count)
        return FALSE;
    float limit = RACE_TRACK_HALF_WIDTH + RACE_CHUNK_CROSS_RADIUS + pad;
    float vertical = RACE_CHUNK_CROSS_VERTICAL + pad;
    unsigned valid_idx[RACE_ROAD_CHUNK_SAMPLES], valid_count = 0;
    for (unsigned s = 0; s < chunk->sample_count && s < RACE_ROAD_CHUNK_SAMPLES; s++) {
        if (race_occluder_sample_valid(chunk->samples[s]))
            valid_idx[valid_count++] = s;
    }
    if (!valid_count)
        return FALSE;
    unsigned seg_count = valid_count > 1 ? valid_count - 1 : 1;
    for (unsigned cs = 0; cs < seg_count; cs++) {
        const float *p0 = chunk->samples[valid_idx[cs]];
        const float *p1 =
            valid_count > 1 ? chunk->samples[valid_idx[cs + 1]] : chunk->samples[valid_idx[0]];
        unsigned track_segs = race_occluder_track_count > 1 ? race_occluder_track_count - 1 : 1;
        for (unsigned i = 0; i < track_segs; i++) {
            unsigned j = (i + 1 < race_occluder_track_count) ? i + 1 : i;
            int ba = race_occluder_track_block[i], bb = race_occluder_track_block[j];
            int seg_lo = ba < bb ? ba : bb;
            int seg_hi = ba > bb ? ba : bb;
            if (seg_hi - seg_lo > 32)
                continue;
            if (seg_hi > chunk->start_block - RACE_CHUNK_SEAM_GAP &&
                seg_lo < chunk->end_block + RACE_CHUNK_SEAM_GAP)
                continue;
            if (race_occluder_segment_hit(p0, p1, race_occluder_track[i], race_occluder_track[j],
                                          limit, vertical))
                return TRUE;
        }
    }
    return FALSE;
}

static BOOL race_occluder_track_hit(const float *pos, float radius, float pad, float vertical) {
    if (!race_hide_occluders || !race_occluder_pose_valid || !pos || !race_occluder_track_count)
        return FALSE;
    float limit = RACE_TRACK_HALF_WIDTH + radius + pad;
    float limit2 = limit * limit;
    for (unsigned i = 0; i < race_occluder_track_count; i++) {
        float ax = race_occluder_track[i][0], ay = race_occluder_track[i][1],
              az = race_occluder_track[i][2];
        float bx = ax, by = ay, bz = az;
        if (i + 1 < race_occluder_track_count) {
            bx = race_occluder_track[i + 1][0];
            by = race_occluder_track[i + 1][1];
            bz = race_occluder_track[i + 1][2];
        }
        float dx = bx - ax, dz = bz - az, len2 = dx * dx + dz * dz, t = 0.0f;
        if (len2 > 0.0001f) {
            t = ((pos[0] - ax) * dx + (pos[2] - az) * dz) / len2;
            if (t < 0.0f)
                t = 0.0f;
            else if (t > 1.0f)
                t = 1.0f;
        }
        float qx = ax + dx * t, qy = ay + (by - ay) * t, qz = az + dz * t;
        float ox = pos[0] - qx, oy = pos[1] - qy, oz = pos[2] - qz;
        if (oy > vertical || oy < -vertical)
            continue;
        if (ox * ox + oz * oz <= limit2)
            return TRUE;
    }
    return FALSE;
}
static BOOL race_occluder_foreign(BYTE *strip, float progress) {
    if (!race_hide_occluders || !race_occluder_pose_valid || !strip)
        return FALSE;
    int cursor = *((int *)(strip + 56)), cursor_b = *((int *)(strip + 60));
    if (cursor_b > 0 && cursor_b < cursor)
        cursor = cursor_b;
    if (cursor <= 0)
        return FALSE;
    float delta = progress - (float)cursor;
    if (delta < 0.0f)
        delta = -delta;
    return delta > 64.0f;
}
/* Project the world point against the final race camera. A building whose
 * origin is outside the road-width band can still cover the road on screen;
 * this test rejects only points that project into the road's screen corridor.
 * It is independent of the world-space distance that caused the old flicker. */
static BOOL race_occluder_screen_hit_extra(const float *pos, float pad, float extra) {
    if (!race_hide_occluders || !race_occluder_camera_valid || !pos)
        return FALSE;
    float dx = pos[0] - race_occluder_camera_pos[0], dy = pos[1] - race_occluder_camera_pos[1],
          dz = pos[2] - race_occluder_camera_pos[2];
    float z = dx * race_occluder_camera_fwd[0] + dy * race_occluder_camera_fwd[1] +
              dz * race_occluder_camera_fwd[2];
    if (z < 1.0f)
        return FALSE;
    float tan_half = tanf(race_occluder_camera_fov * 0.5f * 0.0174532925f);
    if (tan_half < 0.01f)
        return FALSE;
    float scale = tan_half * race_screen_aspect;
    if (scale < 0.0001f)
        return FALSE;
    float sx = (dx * race_occluder_camera_right[0] + dy * race_occluder_camera_right[1] +
                dz * race_occluder_camera_right[2]) /
               (z * scale);
    /* Compare against the road at the building's own depth. Comparing a near
     * building with a far road sample used the wrong perspective and hid
     * whole side blocks. Interpolate between the samples that bracket the
     * building's depth; fall back to the nearest sample at the ends. */
    BOOL found = FALSE;
    float tx = 0.0f, road_y = 0.0f;
    for (unsigned i = 0; i + 1 < race_occluder_track_count; i++) {
        float ax = race_occluder_track[i][0] - race_occluder_camera_pos[0];
        float ay = race_occluder_track[i][1] - race_occluder_camera_pos[1];
        float az = race_occluder_track[i][2] - race_occluder_camera_pos[2];
        float bx = race_occluder_track[i + 1][0] - race_occluder_camera_pos[0];
        float by = race_occluder_track[i + 1][1] - race_occluder_camera_pos[1];
        float bz = race_occluder_track[i + 1][2] - race_occluder_camera_pos[2];
        float da = ax * race_occluder_camera_fwd[0] + ay * race_occluder_camera_fwd[1] +
                   az * race_occluder_camera_fwd[2];
        float db = bx * race_occluder_camera_fwd[0] + by * race_occluder_camera_fwd[1] +
                   bz * race_occluder_camera_fwd[2];
        if (da < 1.0f || db < 1.0f)
            continue;
        if ((da <= z && z <= db) || (db <= z && z <= da)) {
            float span = db - da;
            float t = fabsf(span) > 0.0001f ? (z - da) / span : 0.5f;
            float xa = ax * race_occluder_camera_right[0] + ay * race_occluder_camera_right[1] +
                       az * race_occluder_camera_right[2];
            float xb = bx * race_occluder_camera_right[0] + by * race_occluder_camera_right[1] +
                       bz * race_occluder_camera_right[2];
            float txa = xa / (da * scale), txb = xb / (db * scale);
            tx = txa + (txb - txa) * t;
            road_y = race_occluder_track[i][1] +
                     (race_occluder_track[i + 1][1] - race_occluder_track[i][1]) * t;
            found = TRUE;
            break;
        }
    }
    if (!found) {
        float best = 1e30f;
        for (unsigned i = 0; i < race_occluder_track_count; i++) {
            float ex = race_occluder_track[i][0] - race_occluder_camera_pos[0];
            float ey = race_occluder_track[i][1] - race_occluder_camera_pos[1];
            float ez = race_occluder_track[i][2] - race_occluder_camera_pos[2];
            float depth = ex * race_occluder_camera_fwd[0] + ey * race_occluder_camera_fwd[1] +
                          ez * race_occluder_camera_fwd[2];
            if (depth < 1.0f)
                continue;
            float delta = fabsf(depth - z);
            if (delta < best) {
                best = delta;
                tx = (ex * race_occluder_camera_right[0] + ey * race_occluder_camera_right[1] +
                      ez * race_occluder_camera_right[2]) /
                     (depth * scale);
                road_y = race_occluder_track[i][1];
                found = TRUE;
            }
        }
        if (!found || best > 25.0f)
            return FALSE;
    }
    /* A city below an overpass shares the road's screen X but not its height.
     * Reject only geometry far below the road; overhead bridges and towers
     * cross the track view from above and must still be hidden. */
    if (road_y - pos[1] > 60.0f)
        return FALSE;
    /* The road is about 12 m wide. Ordinary buildings get a narrow band to
     * avoid side pop-in; track arches and overhead structures pass a wider
     * `extra` allowance because their origin sits outside the road. */
    float limit = (RACE_TRACK_HALF_WIDTH + 4.0f + extra) / (z * scale);
    return fabsf(sx - tx) <= limit + pad;
}
static BOOL race_occluder_screen_hit(const float *pos, float pad) {
    return race_occluder_screen_hit_extra(pos, pad, 0.0f);
}
/* Track arches and overhead structures (types 11/12) usually originate beside
 * or above the road even though the structure spans it. Use a wider lateral
 * band for them only; ordinary buildings keep the narrow screen corridor. */
/* Query elGraphicsDevice::getModelExtents (vtable +64, RVA 0x80d408) — the
 * exact same call gaTrackStrip uses at spawn time — and cache per model token. */
static BOOL race_occluder_model_extents(BYTE *base, void *visual, float *size_out,
                                        float *center_out) {
    if (!base || !visual || !readable(visual, 88))
        return FALSE;
    DWORD token = ((const RrSceneVisual *)visual)->model_token;
    if (!token)
        return FALSE;
    for (unsigned i = 0; i < race_model_extent_count; i++) {
        if (race_model_extents[i].token == token) {
            if (!race_model_extents[i].valid)
                return FALSE;
            memcpy(size_out, race_model_extents[i].size, sizeof(float) * 3);
            memcpy(center_out, race_model_extents[i].center, sizeof(float) * 3);
            return TRUE;
        }
    }
    if (!readable(base + 0x80d408, 4))
        return FALSE;
    void *gfx = *(void **)(base + 0x80d408);
    if (!gfx || !readable(gfx, 4))
        return FALSE;
    void **vtable = *(void ***)gfx;
    if (!vtable || !readable(vtable, 68))
        return FALSE;
    RaceModelExtents query = (RaceModelExtents)vtable[16];
    if (!query)
        return FALSE;
    float size[3] = {0, 0, 0}, center[3] = {0, 0, 0};
    BOOL ok = query(gfx, &((RrSceneVisual *)visual)->model_token, size, center, 1) != 0 &&
              isfinite(size[0]) &&
              isfinite(size[1]) && isfinite(size[2]) && isfinite(center[0]) &&
              isfinite(center[1]) && isfinite(center[2]) && size[0] > 0.05f && size[0] < 2000.0f &&
              size[1] > 0.05f && size[1] < 2000.0f && size[2] > 0.05f && size[2] < 2000.0f;
    if (race_model_extent_count < RACE_MODEL_EXTENT_CACHE_MAX) {
        RaceModelExtentEntry *e = &race_model_extents[race_model_extent_count++];
        e->token = token;
        e->valid = ok;
        memcpy(e->size, size, sizeof(size));
        memcpy(e->center, center, sizeof(center));
    }
    if (ok && !race_model_extents_announced) {
        race_model_extents_announced = TRUE;
        char msg[200];
        snprintf(msg, sizeof(msg),
                 "Occluder model extents active: token=0x%lx size=(%.1f,%.1f,%.1f) "
                 "center=(%.1f,%.1f,%.1f).",
                 (unsigned long)token, size[0], size[1], size[2], center[0], center[1], center[2]);
        log_line(msg);
    }
    if (!ok)
        return FALSE;
    memcpy(size_out, size, sizeof(size));
    memcpy(center_out, center, sizeof(center));
    return TRUE;
}
/* Exact 3D oriented bounding box vs road-polyline segment test. Uses the
 * visual's 3x4 world matrix at +40 and the model's exact local size/center,
 * expanded by the playable road half-width and car/camera vertical clearance.
 * View-independent: roadside buildings that clear the track never pop. */
static BOOL race_occluder_obb_hit(const float *m, const float *size, const float *center,
                                  float pad) {
    if (!race_hide_occluders || !race_occluder_pose_valid || !m || !size || !center ||
        !race_occluder_track_count)
        return FALSE;
    float ax[3] = {m[0], m[1], m[2]}, ay[3] = {m[3], m[4], m[5]}, az[3] = {m[6], m[7], m[8]};
    float lx = sqrtf(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
    float ly = sqrtf(ay[0] * ay[0] + ay[1] * ay[1] + ay[2] * ay[2]);
    float lz = sqrtf(az[0] * az[0] + az[1] * az[1] + az[2] * az[2]);
    if (!(lx > 0.0001f && ly > 0.0001f && lz > 0.0001f))
        return FALSE;
    float c[3];
    for (int k = 0; k < 3; k++) {
        c[k] = m[9 + k] + ax[k] * center[0] + ay[k] * center[1] + az[k] * center[2];
        ax[k] /= lx;
        ay[k] /= ly;
        az[k] /= lz;
    }
    float hx = size[0] * 0.5f * lx + RACE_TRACK_HALF_WIDTH + pad;
    float hy = size[1] * 0.5f * ly + 6.0f + pad;
    float hz = size[2] * 0.5f * lz + RACE_TRACK_HALF_WIDTH + pad;
    float half[3] = {hx, hy, hz};
    for (unsigned i = 0; i < race_occluder_track_count; i++) {
        float p0[3] = {race_occluder_track[i][0], race_occluder_track[i][1] + 2.5f,
                       race_occluder_track[i][2]};
        float p1[3] = {p0[0], p0[1], p0[2]};
        if (i + 1 < race_occluder_track_count) {
            p1[0] = race_occluder_track[i + 1][0];
            p1[1] = race_occluder_track[i + 1][1] + 2.5f;
            p1[2] = race_occluder_track[i + 1][2];
        }
        float d0[3] = {p0[0] - c[0], p0[1] - c[1], p0[2] - c[2]};
        float d1[3] = {p1[0] - c[0], p1[1] - c[1], p1[2] - c[2]};
        float a[3] = {d0[0] * ax[0] + d0[1] * ax[1] + d0[2] * ax[2],
                      d0[0] * ay[0] + d0[1] * ay[1] + d0[2] * ay[2],
                      d0[0] * az[0] + d0[1] * az[1] + d0[2] * az[2]};
        float b[3] = {d1[0] * ax[0] + d1[1] * ax[1] + d1[2] * ax[2],
                      d1[0] * ay[0] + d1[1] * ay[1] + d1[2] * ay[2],
                      d1[0] * az[0] + d1[1] * az[1] + d1[2] * az[2]};
        float tmin = 0.0f, tmax = 1.0f;
        BOOL hit = TRUE;
        for (int axis = 0; axis < 3; axis++) {
            float seg = b[axis] - a[axis];
            if (fabsf(seg) < 0.0001f) {
                if (a[axis] < -half[axis] || a[axis] > half[axis]) {
                    hit = FALSE;
                    break;
                }
            } else {
                float t0 = (-half[axis] - a[axis]) / seg;
                float t1 = (half[axis] - a[axis]) / seg;
                if (t0 > t1) {
                    float tmp = t0;
                    t0 = t1;
                    t1 = tmp;
                }
                if (t0 > tmin)
                    tmin = t0;
                if (t1 < tmax)
                    tmax = t1;
                if (tmin > tmax) {
                    hit = FALSE;
                    break;
                }
            }
        }
        if (hit)
            return TRUE;
    }
    return FALSE;
}
static BOOL race_occluder_visual_hit(BYTE *base, void *visual, float pad) {
    if (!visual || !readable(visual, 132))
        return FALSE;
    float size[3], center[3];
    if (race_occluder_model_extents(base, visual, size, center))
        return race_occluder_obb_hit(((const RrSceneVisual *)visual)->matrix, size, center, pad);
    float *pos = ((RrSceneVisual *)visual)->position;
    return race_occluder_track_hit(pos, 3.0f, pad, 60.0f);
}
static __attribute__((unused)) BOOL race_occluder_structure_hit(const float *pos, float pad) {
    return pos && (race_occluder_track_hit(pos, 30.0f, pad, 80.0f) ||
                   race_occluder_screen_hit_extra(pos, pad, 24.0f));
}
static void race_occluder_build_camera(BYTE *base) {
    race_occluder_camera_valid = FALSE;
    if (!base)
        return;
    void *camera = race_photo_final_camera(base, NULL);
    if (!camera || !readable(camera, 116))
        return;
    float *m = ((RrRenderCamera *)camera)->view_matrix;
    for (int i = 0; i < 3; i++) {
        race_occluder_camera_right[i] = m[i];
        race_occluder_camera_fwd[i] = m[6 + i];
    }
    float length = race_occluder_camera_fwd[0] * race_occluder_camera_fwd[0] +
                   race_occluder_camera_fwd[1] * race_occluder_camera_fwd[1] +
                   race_occluder_camera_fwd[2] * race_occluder_camera_fwd[2];
    if (!(length > 0.0001f))
        return;
    length = sqrtf(length);
    for (int i = 0; i < 3; i++)
        race_occluder_camera_fwd[i] /= length;
    length = race_occluder_camera_right[0] * race_occluder_camera_right[0] +
             race_occluder_camera_right[1] * race_occluder_camera_right[1] +
             race_occluder_camera_right[2] * race_occluder_camera_right[2];
    if (!(length > 0.0001f))
        return;
    length = sqrtf(length);
    for (int i = 0; i < 3; i++)
        race_occluder_camera_right[i] /= length;
    race_occluder_camera_pos[0] = m[9];
    race_occluder_camera_pos[1] = m[10];
    race_occluder_camera_pos[2] = m[11];
    float fov = ((const RrRenderCamera *)camera)->fov;
    if (fov >= 20.0f && fov <= 120.0f)
        race_occluder_camera_fov = fov;
    race_occluder_camera_valid = TRUE;
}
/* Keep an occluder hidden for a short time after the last fresh hit. The
 * camera and screen position jitter at the corridor edge; without a hold the
 * same building toggles every frame. */
static void race_occluder_prune(unsigned now) {
    unsigned out = 0;
    for (unsigned i = 0; i < race_occluder_held_count; i++) {
        if (now < race_occluder_held_until[i]) {
            if (out != i) {
                race_occluder_held_visual[out] = race_occluder_held_visual[i];
                race_occluder_held_until[out] = race_occluder_held_until[i];
            }
            out++;
        }
    }
    race_occluder_held_count = out;
}
static BOOL race_occluder_held(void *visual, unsigned now) {
    if (!visual)
        return FALSE;
    for (unsigned i = 0; i < race_occluder_held_count; i++)
        if (race_occluder_held_visual[i] == visual && now < race_occluder_held_until[i])
            return TRUE;
    return FALSE;
}
static void race_occluder_hold(void *visual, unsigned now) {
    if (!visual)
        return;
    for (unsigned i = 0; i < race_occluder_held_count; i++) {
        if (race_occluder_held_visual[i] == visual) {
            race_occluder_held_until[i] = now + RACE_OCCLUDER_HOLD_FRAMES;
            return;
        }
    }
    unsigned slot = race_occluder_held_count;
    if (slot >= RACE_OCCLUDER_HOLD_MAX) {
        slot = 0;
        for (unsigned i = 1; i < race_occluder_held_count; i++)
            if (race_occluder_held_until[i] < race_occluder_held_until[slot])
                slot = i;
    } else
        race_occluder_held_count++;
    race_occluder_held_visual[slot] = visual;
    race_occluder_held_until[slot] = now + RACE_OCCLUDER_HOLD_FRAMES;
}
static void race_occluder_clear(void) {
    race_occluder_held_count = 0;
    race_model_extent_count = 0;
    race_model_extents_announced = FALSE;
}
/* Locate the player's actual block index from the captured 3D road chunks.
 * Dividing travel distance by average block length drifts hundreds of blocks
 * ahead of the car on long tracks, which shifted the entire occluder polyline
 * off the player's road. Match 3D distance + travel direction instead, using
 * the distance estimate only as a gentle tie-breaker where two loops cross. */
static int race_occluder_locate_block(int estimate) {
    if (!race_occluder_pose_valid || !race_culling_road_chunk_count)
        return estimate;
    int best_block = estimate;
    float best_score = 1e30f;
    float best_dist2 = 1e30f;
    for (unsigned i = 0; i < race_culling_road_chunk_count; i++) {
        RaceRoadChunk *chunk = &race_culling_road_chunks[i];
        if (!chunk->strip || !chunk->sample_count)
            continue;
        unsigned count = chunk->sample_count;
        for (unsigned s = 0; s < count; s++) {
            if (!race_occluder_sample_valid(chunk->samples[s]))
                continue;
            float dx = chunk->samples[s][0] - race_occluder_pos[0];
            float dy = chunk->samples[s][1] - race_occluder_pos[1];
            float dz = chunk->samples[s][2] - race_occluder_pos[2];
            float dist2 = dx * dx + dy * dy + dz * dz;
            float penalty = 0.0f;
            /* Disambiguate opposite-direction crossings using the chunk tangent. */
            unsigned a = s > 0 ? s - 1 : s, b = s + 1 < count ? s + 1 : s;
            if (a != b && race_occluder_sample_valid(chunk->samples[a]) &&
                race_occluder_sample_valid(chunk->samples[b])) {
                float tx = chunk->samples[b][0] - chunk->samples[a][0];
                float ty = chunk->samples[b][1] - chunk->samples[a][1];
                float tz = chunk->samples[b][2] - chunk->samples[a][2];
                float tlen = sqrtf(tx * tx + ty * ty + tz * tz);
                if (tlen > 0.01f) {
                    float dot = (tx * race_occluder_fwd[0] + ty * race_occluder_fwd[1] +
                                 tz * race_occluder_fwd[2]) /
                                tlen;
                    if (dot < 0.0f)
                        penalty += 2500.0f;
                }
            }
            int span = chunk->end_block - chunk->start_block;
            int block = count > 1 ? chunk->start_block + (int)((span * (int)s) / (int)(count - 1))
                                  : chunk->start_block + span / 2;
            if (estimate >= 0) {
                float db = (float)(block - estimate);
                penalty += 0.00005f * db * db;
            }
            float score = dist2 + penalty;
            if (score < best_score) {
                best_score = score;
                best_dist2 = dist2;
                best_block = block;
            }
        }
    }
    return best_dist2 < 10000.0f ? best_block : estimate;
}
/* Collect the current road's centre line from the captured chunks. Only the
 * player's block window is used, so a foreign loop is not included as "the
 * road" and cannot keep itself visible. */
static void race_occluder_build_track(void) {
    race_occluder_track_count = 0;
    if (!race_hide_occluders || !race_occluder_pose_valid)
        return;
    if (race_occluder_block >= 0) {
        /* With the exact 3D-matched block, 24 blocks (~96 m) behind covers any
         * building the car is driving through without pulling distant behind
         * loops into the polyline, and 80 blocks (~320 m) covers the road ahead. */
        int min = race_occluder_block - 24, max = race_occluder_block + 80;
        for (unsigned i = 0;
             i < race_culling_road_chunk_count && race_occluder_track_count < RACE_TRACK_POINT_MAX;
             i++) {
            RaceRoadChunk *chunk = &race_culling_road_chunks[i];
            if (!chunk->strip || !chunk->sample_count)
                continue;
            if (chunk->end_block < min || chunk->start_block > max)
                continue;
            unsigned count = chunk->sample_count;
            int span = chunk->end_block - chunk->start_block;
            for (unsigned s = 0; s < count && race_occluder_track_count < RACE_TRACK_POINT_MAX;
                 s++) {
                if (!race_occluder_sample_valid(chunk->samples[s]))
                    continue;
                int sample_block =
                    count > 1 ? chunk->start_block + (int)((span * (int)s) / (int)(count - 1))
                              : chunk->start_block + span / 2;
                race_occluder_track_block[race_occluder_track_count] = sample_block;
                memcpy(race_occluder_track[race_occluder_track_count++], chunk->samples[s],
                       sizeof(float) * 3);
            }
        }
        /* The distance estimate can overshoot the last block at the finish, so
         * the window can miss every chunk. Fall back to the nearest chunks by
         * block distance, not a straight line: the final road may still curve. */
        if (!race_occluder_track_count) {
            BOOL fallback = TRUE;
            unsigned best = 0;
            int best_gap = 0x7fffffff;
            for (unsigned i = 0; i < race_culling_road_chunk_count; i++) {
                RaceRoadChunk *chunk = &race_culling_road_chunks[i];
                if (!chunk->strip || !chunk->sample_count)
                    continue;
                int gap = race_occluder_block < chunk->start_block
                              ? chunk->start_block - race_occluder_block
                          : race_occluder_block >= chunk->end_block
                              ? race_occluder_block - chunk->end_block
                              : 0;
                if (gap < best_gap) {
                    best_gap = gap;
                    best = i;
                }
            }
            unsigned from = best > 0 ? best - 1 : 0,
                     to = best + 1 < race_culling_road_chunk_count ? best + 1 : best;
            for (unsigned i = from; i <= to && race_occluder_track_count < RACE_TRACK_POINT_MAX;
                 i++) {
                RaceRoadChunk *chunk = &race_culling_road_chunks[i];
                if (!chunk->strip || !chunk->sample_count)
                    continue;
                unsigned count = chunk->sample_count;
                int span = chunk->end_block - chunk->start_block;
                for (unsigned s = 0; s < count && race_occluder_track_count < RACE_TRACK_POINT_MAX;
                     s++) {
                    if (!race_occluder_sample_valid(chunk->samples[s]))
                        continue;
                    int sample_block =
                        count > 1 ? chunk->start_block + (int)((span * (int)s) / (int)(count - 1))
                                  : chunk->start_block + span / 2;
                    race_occluder_track_block[race_occluder_track_count] = sample_block;
                    memcpy(race_occluder_track[race_occluder_track_count++], chunk->samples[s],
                           sizeof(float) * 3);
                }
            }
            /* The nearest chunks are ahead of the car; anchor the polyline at
             * the player so the first segment follows the actual view line. */
            if (fallback && race_occluder_track_count &&
                race_occluder_track_count < RACE_TRACK_POINT_MAX) {
                memmove(&race_occluder_track[1], &race_occluder_track[0],
                        sizeof(float) * 3 * race_occluder_track_count);
                memmove(&race_occluder_track_block[1], &race_occluder_track_block[0],
                        sizeof(int) * race_occluder_track_count);
                race_occluder_track_block[0] = race_occluder_block;
                race_occluder_track[0][0] = race_occluder_pos[0];
                race_occluder_track[0][1] = race_occluder_pos[1];
                race_occluder_track[0][2] = race_occluder_pos[2];
                race_occluder_track_count++;
            }
        }
        /* The samples now bracket the car, so the segment between the last
         * behind sample and the first ahead sample is the view line through the
         * player; no synthetic point is needed. */
    }
    if (!race_occluder_track_count) {
        static const float ahead[] = {-80.0f, -40.0f, 0.0f, 20.0f, 50.0f, 100.0f, 200.0f};
        for (unsigned i = 0; i < 7; i++) {
            race_occluder_track[i][0] = race_occluder_pos[0] + race_occluder_fwd[0] * ahead[i];
            race_occluder_track[i][1] = race_occluder_pos[1] + race_occluder_fwd[1] * ahead[i];
            race_occluder_track[i][2] = race_occluder_pos[2] + race_occluder_fwd[2] * ahead[i];
        }
        race_occluder_track_count = 7;
    }
}
static float race_occluder_bbox_distance(const RaceRoadChunk *chunk) {
    float sum = 0.0f;
    for (int k = 0; k < 3; k++) {
        float v = race_occluder_pos[k];
        if (v < chunk->lo[k]) {
            float d = chunk->lo[k] - v;
            sum += d * d;
        } else if (v > chunk->hi[k]) {
            float d = v - chunk->hi[k];
            sum += d * d;
        }
    }
    return sqrtf(sum);
}
static void race_culling_hide_visual(void *visual, BOOL building) {
    if (!visual || !readable(visual, 132))
        return;
    race_visual_hide(visual);
    if (race_culling_visual)
        race_culling_visual(visual, 0);
    if (building)
        race_occluder_buildings++;
    else
        race_occluder_blocks++;
}
/* Type 13 strips that stay native still need their on-road buildings hidden;
 * this path never forces the remaining buildings. */
static void race_culling_building_occluders(BYTE *base, BYTE *strip) {
    if (!race_hide_occluders || !readable(strip, 424))
        return;
    BYTE *blocks = *(BYTE **)(strip + 152), *end = *(BYTE **)(strip + 156);
    void **visuals = *(void ***)(strip + 164);
    if (!blocks || !end || end < blocks || (size_t)(end - blocks) > 10000 * 88 ||
        ((size_t)(end - blocks) % 88) || !visuals || !readable(visuals, 4))
        return;
    for (BYTE *block = blocks; block < end; block += 88) {
        int index = *((int *)(block + 80));
        if (index < 0 || index >= 10000)
            continue;
        void *visual = *((void **)((BYTE *)visuals + index * 4));
        if (!visual || !readable(visual, 132))
            continue;
        float pad = ((const RrSceneVisual *)visual)->visible == 0 ? 1.5f : 0.0f;
        BOOL hit = race_occluder_visual_hit(base, visual, pad);
        BOOL held = race_occluder_held(visual, race_culling_frames);
        if (hit)
            race_occluder_hold(visual, race_culling_frames);
        if (hit || held)
            race_culling_hide_visual(visual, TRUE);
    }
}
