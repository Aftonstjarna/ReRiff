#include <math.h>
/* Optional track culling disable.
 *
 * The race manager keeps every gaTriggerCullingVolume that was created from
 * the track. Each volume owns the props/triggers for a section and the game
 * hides the whole section when its per-view visibility counters reach zero.
 * Writing the counters non-zero keeps those sections eligible on the next
 * tick. While the race is paused the trigger manager does not tick, so the
 * paused path also forces the volume's existing onVisible callbacks.
 *
 * Opt-in: [graphics] disable_culling=1 in client.ini. Restart to apply.
 */
typedef void (__thiscall *RaceCullingVisible)(void *,int,BYTE);
typedef void (__cdecl *RaceCullingVisualVisible)(void *,BYTE);
typedef void (__cdecl *RaceCullingTrackTick)(void *,float *);
typedef void (__cdecl *RaceCullingStripTick)(void *,BYTE,BYTE,float,void *);
typedef void *(__cdecl *RaceCullingBackNode)(void *,void **,float *);

#include "gaTrackStrip_ctor_blob.h"

static BOOL race_culling_enabled,race_culling_trace,race_culling_trace_announced,race_culling_visual_announced;
static unsigned race_culling_frames,race_culling_volume_count,race_culling_valid_count,race_culling_forced_count,race_culling_prop_count,race_culling_prop_forced;
static unsigned race_culling_ramp_count,race_culling_ramp_forced,race_culling_cuboid_count,race_culling_segment_count;
static unsigned race_culling_strip_count,race_culling_strip_block_count,race_culling_strip_forced;
static unsigned race_culling_block_unique,race_culling_block_duplicate;
static unsigned race_building_strips,race_building_blocks,race_building_visible;
static BOOL race_retain_buildings;
static float race_culling_block_min,race_culling_block_max;
static BOOL race_culling_pool_expanded;
static BOOL race_track_pool_relocated;
static BYTE *race_track_pool_base;
static int race_retention_tier;
static int race_retention_pool;
static int race_retention_block_cap;
static int race_window_behind,race_window_ahead;
static float race_player_distance;
/* Tier retention is expressed in strip blocks. Convert the block window to
 * world units once per track so props, prop nodes and ramps use the same
 * behind limit as the retained road/wall strips. */
static float race_culling_block_distance=4.0f;
static float race_culling_release_window;
static BOOL race_culling_widen_behind(BYTE *base,double behind);
static BOOL race_prop_gate_active;
static float race_prop_gate_behind,race_prop_gate_ahead,race_prop_gate_pos[3],race_prop_gate_fwd[3];
static int race_track_block_total;
static void *race_culling_prewarm_done;
static void *race_culling_prewarm_road;
static float race_culling_prewarm_track_len;
static RaceCullingVisible race_culling_force_visible,race_culling_on_visible;
static RaceCullingVisualVisible race_culling_visual;
typedef void (__cdecl *RaceCullingContextDirty)(void *);
static RaceCullingContextDirty race_culling_context_dirty;
static RaceCullingTrackTick race_culling_track_tick;
static RaceCullingStripTick race_culling_strip_tick;
static RaceCullingBackNode race_culling_back_node;
typedef void *(__cdecl *RaceCullingStripCtor)(void *,int);
typedef void (__thiscall *RaceCullingSetCollision)(void *,BYTE);
typedef BYTE (__thiscall *RaceModelExtents)(void *,void *,float *,float *,BYTE);
#define RACE_MODEL_EXTENT_CACHE_MAX 128
typedef struct {DWORD token;BOOL valid;float size[3],center[3];} RaceModelExtentEntry;
static RaceModelExtentEntry race_model_extents[RACE_MODEL_EXTENT_CACHE_MAX];
static unsigned race_model_extent_count;
static BOOL race_model_extents_announced;
typedef void *(__cdecl *RaceCullingOperatorNew)(size_t);
typedef void (__cdecl *RaceCullingOperatorDelete)(void *);
/* The capture buffer must hold the whole track: the road mesh wraps at the
 * capacity, so a short buffer overwrites the start with the end of the track.
 * 131072 vertices covers ~14500 blocks; the pre-race window is reused. */
#define RACE_CAPTURE_VERTEX_CAP 131072u
#define RACE_ROAD_CHUNK_MAX 256
#define RACE_ROAD_CHUNK_VERTS 512u
#define RACE_ROAD_CHUNK_OVERLAP 32u
#define RACE_ROAD_CHUNK_STRIDE (RACE_ROAD_CHUNK_VERTS-RACE_ROAD_CHUNK_OVERLAP)
#define RACE_ROAD_CHUNK_SAMPLES 8
/* Road samples used by the occluder test. The road is about 12 m wide, so a
 * point within this half-width (plus the object's radius) is on the track. */
#define RACE_TRACK_HALF_WIDTH 6.0f
#define RACE_TRACK_POINT_MAX 160
typedef struct {BYTE *strip;int start_block,end_block;float lo[3],hi[3];float samples[RACE_ROAD_CHUNK_SAMPLES][3];unsigned sample_count;} RaceRoadChunk;
static RaceCullingStripCtor race_culling_strip_ctor;
static RaceCullingSetCollision race_culling_set_collision;
static RaceCullingOperatorNew race_culling_operator_new;
static RaceCullingOperatorDelete race_culling_operator_delete;
static BYTE *race_capture_vertices;
static unsigned race_capture_vertex_capacity;
static RaceRoadChunk race_culling_road_chunks[RACE_ROAD_CHUNK_MAX];
static unsigned race_culling_road_chunk_count;
/* Occluder pass: hide scenery/buildings and foreign progress that cross the
 * corridor of the road the car is actually on. */
static BOOL race_hide_occluders,race_hide_foreign_road;
static BOOL race_occluder_pose_valid;
static float race_occluder_pos[3],race_occluder_fwd[3];
static int race_occluder_block;
static unsigned race_occluder_buildings,race_occluder_blocks,race_occluder_chunks,race_occluder_diag_count;
static float race_occluder_track[RACE_TRACK_POINT_MAX][3];
static unsigned race_occluder_track_count;
static BOOL race_occluder_camera_valid;
static float race_occluder_camera_pos[3],race_occluder_camera_right[3],race_occluder_camera_fwd[3];
static float race_occluder_camera_fov=70.0f,race_screen_aspect=16.0f/9.0f;
#define RACE_OCCLUDER_HOLD_MAX 256
#define RACE_OCCLUDER_HOLD_FRAMES 45
static void *race_occluder_held_visual[RACE_OCCLUDER_HOLD_MAX];
static unsigned race_occluder_held_until[RACE_OCCLUDER_HOLD_MAX];
static unsigned race_occluder_held_count;
static BOOL race_culling_player_pose(BYTE *base,float *pos,float *fwd);
static float race_culling_player_distance(BYTE *base);
static BOOL race_occluder_sample_valid(const float *p);
/* Side type-6 strips reuse the original sign tick at a shifted pace time.
 * Each one adds a forward window of scrolling base/glow signs without
 * touching the original strip's +268/+300 arrays or its destructor. */
static void *race_sign_strips[4];
static int race_sign_strip_count;
static void *race_sign_manager;
static BOOL race_sign_announced;
__declspec(dllexport) int __cdecl ReRiffConfigureCullingVisible(void *callback){
    if(!callback)return 0;race_culling_visual=(RaceCullingVisualVisible)callback;return 1;
}
__declspec(dllexport) int __cdecl ReRiffConfigureCullingTrackTick(void *callback){
    if(!callback)return 0;race_culling_track_tick=(RaceCullingTrackTick)callback;return 1;
}
__declspec(dllexport) int __cdecl ReRiffConfigureCullingStripTick(void *callback){
    if(!callback)return 0;race_culling_strip_tick=(RaceCullingStripTick)callback;return 1;
}
__declspec(dllexport) int __cdecl ReRiffConfigureCullingBackNode(void *callback){
    if(!callback)return 0;race_culling_back_node=(RaceCullingBackNode)callback;return 1;
}
__declspec(dllexport) int __cdecl ReRiffConfigureCullingStripCtor(void *callback){
    if(!callback)return 0;race_culling_strip_ctor=(RaceCullingStripCtor)callback;return 1;
}
static void race_culling_force_custom(BYTE *strip,BOOL visible){
    BYTE *custom=*(BYTE **)(strip+256);
    if(!custom||!readable(custom,180))return;
    *((BYTE *)custom+20)=visible?1:0;
    if(!visible){
        /* Hiding only the custom mesh left its rail/sign visuals visible, so a
         * "culled" crossing loop still appeared as a ring of neon rails. */
        for(int off=268;off<=300;off+=32){
            for(int i=0;i<8;i++){
                void **slot=(void **)(strip+off+i*4);
                if(!readable(slot,4))continue;
                void *rail=*slot;
                if(!rail||!readable(rail,132))continue;
                *((BYTE *)rail+20)=0;
                if(race_culling_visual)race_culling_visual(rail,0);
            }
        }
        return;
    }
    *((BYTE *)custom+137)&=(BYTE)~1;
    *((DWORD *)((BYTE *)custom+128))=0x0FFF;
    BYTE *shader=*(BYTE **)(custom+152);
    if(shader&&readable(shader,1592)){
        *((float *)(shader+1576))=0.0f;
        *((float *)(shader+1580))=100000.0f;
        *((float *)(shader+1584))=0.0f;
        *((float *)(shader+1588))=100000.0f;
    }
    /* The road rails/signs are the elSSP<elVisual3d> arrays at +268 and +300. */
    for(int off=268;off<=300;off+=32){
        for(int i=0;i<8;i++){
            void **slot=(void **)(strip+off+i*4);
            if(!readable(slot,4))continue;
            void *rail=*slot;
            if(!rail||!readable(rail,132))continue;
            *((BYTE *)rail+20)=visible?1:0;
            if(!visible)continue;
            *((BYTE *)rail+137)&=(BYTE)~1;
            *((DWORD *)((BYTE *)rail+128))=0x0FFF;
        }
    }
}
/* A point is on the road when its horizontal distance to a sample of the
 * current track is within half the road width plus the object radius. The
 * samples come from the captured road mesh, so a parallel section or a
 * roadside building does not match; only geometry that crosses the road does.
 * `pad` is a hysteresis margin for objects that are already hidden. */
static BOOL race_occluder_track_hit(const float *pos,float radius,float pad,float vertical){
    if(!race_hide_occluders||!race_occluder_pose_valid||!pos||!race_occluder_track_count)return FALSE;
    float limit=RACE_TRACK_HALF_WIDTH+radius+pad;
    float limit2=limit*limit;
    for(unsigned i=0;i<race_occluder_track_count;i++){
        float ax=race_occluder_track[i][0],ay=race_occluder_track[i][1],az=race_occluder_track[i][2];
        float bx=ax,by=ay,bz=az;
        if(i+1<race_occluder_track_count){
            bx=race_occluder_track[i+1][0];by=race_occluder_track[i+1][1];bz=race_occluder_track[i+1][2];
        }
        float dx=bx-ax,dz=bz-az,len2=dx*dx+dz*dz,t=0.0f;
        if(len2>0.0001f){
            t=((pos[0]-ax)*dx+(pos[2]-az)*dz)/len2;
            if(t<0.0f)t=0.0f;else if(t>1.0f)t=1.0f;
        }
        float qx=ax+dx*t,qy=ay+(by-ay)*t,qz=az+dz*t;
        float ox=pos[0]-qx,oy=pos[1]-qy,oz=pos[2]-qz;
        if(oy>vertical||oy<-vertical)continue;
        if(ox*ox+oz*oz<=limit2)return TRUE;
    }
    return FALSE;
}
static BOOL race_occluder_foreign(BYTE *strip,float progress){
    if(!race_hide_occluders||!race_occluder_pose_valid||!strip)return FALSE;
    int cursor=*((int *)(strip+56)),cursor_b=*((int *)(strip+60));
    if(cursor_b>0&&cursor_b<cursor)cursor=cursor_b;
    if(cursor<=0)return FALSE;
    float delta=progress-(float)cursor;
    if(delta<0.0f)delta=-delta;
    return delta>64.0f;
}
/* Project the world point against the final race camera. A building whose
 * origin is outside the road-width band can still cover the road on screen;
 * this test rejects only points that project into the road's screen corridor.
 * It is independent of the world-space distance that caused the old flicker. */
static BOOL race_occluder_screen_hit_extra(const float *pos,float pad,float extra){
    if(!race_hide_occluders||!race_occluder_camera_valid||!pos)return FALSE;
    float dx=pos[0]-race_occluder_camera_pos[0],dy=pos[1]-race_occluder_camera_pos[1],dz=pos[2]-race_occluder_camera_pos[2];
    float z=dx*race_occluder_camera_fwd[0]+dy*race_occluder_camera_fwd[1]+dz*race_occluder_camera_fwd[2];
    if(z<1.0f)return FALSE;
    float tan_half=tanf(race_occluder_camera_fov*0.5f*0.0174532925f);
    if(tan_half<0.01f)return FALSE;
    float scale=tan_half*race_screen_aspect;
    if(scale<0.0001f)return FALSE;
    float sx=(dx*race_occluder_camera_right[0]+dy*race_occluder_camera_right[1]+dz*race_occluder_camera_right[2])/(z*scale);
    /* Compare against the road at the building's own depth. Comparing a near
     * building with a far road sample used the wrong perspective and hid
     * whole side blocks. Interpolate between the samples that bracket the
     * building's depth; fall back to the nearest sample at the ends. */
    BOOL found=FALSE;float tx=0.0f,road_y=0.0f;
    for(unsigned i=0;i+1<race_occluder_track_count;i++){
        float ax=race_occluder_track[i][0]-race_occluder_camera_pos[0];
        float ay=race_occluder_track[i][1]-race_occluder_camera_pos[1];
        float az=race_occluder_track[i][2]-race_occluder_camera_pos[2];
        float bx=race_occluder_track[i+1][0]-race_occluder_camera_pos[0];
        float by=race_occluder_track[i+1][1]-race_occluder_camera_pos[1];
        float bz=race_occluder_track[i+1][2]-race_occluder_camera_pos[2];
        float da=ax*race_occluder_camera_fwd[0]+ay*race_occluder_camera_fwd[1]+az*race_occluder_camera_fwd[2];
        float db=bx*race_occluder_camera_fwd[0]+by*race_occluder_camera_fwd[1]+bz*race_occluder_camera_fwd[2];
        if(da<1.0f||db<1.0f)continue;
        if((da<=z&&z<=db)||(db<=z&&z<=da)){
            float span=db-da;
            float t=fabsf(span)>0.0001f?(z-da)/span:0.5f;
            float xa=ax*race_occluder_camera_right[0]+ay*race_occluder_camera_right[1]+az*race_occluder_camera_right[2];
            float xb=bx*race_occluder_camera_right[0]+by*race_occluder_camera_right[1]+bz*race_occluder_camera_right[2];
            float txa=xa/(da*scale),txb=xb/(db*scale);
            tx=txa+(txb-txa)*t;
            road_y=race_occluder_track[i][1]+(race_occluder_track[i+1][1]-race_occluder_track[i][1])*t;
            found=TRUE;break;
        }
    }
    if(!found){
        float best=1e30f;
        for(unsigned i=0;i<race_occluder_track_count;i++){
            float ex=race_occluder_track[i][0]-race_occluder_camera_pos[0];
            float ey=race_occluder_track[i][1]-race_occluder_camera_pos[1];
            float ez=race_occluder_track[i][2]-race_occluder_camera_pos[2];
            float depth=ex*race_occluder_camera_fwd[0]+ey*race_occluder_camera_fwd[1]+ez*race_occluder_camera_fwd[2];
            if(depth<1.0f)continue;
            float delta=fabsf(depth-z);
            if(delta<best){best=delta;tx=(ex*race_occluder_camera_right[0]+ey*race_occluder_camera_right[1]+ez*race_occluder_camera_right[2])/(depth*scale);road_y=race_occluder_track[i][1];found=TRUE;}
        }
        if(!found||best>25.0f)return FALSE;
    }
    /* A city below an overpass shares the road's screen X but not its height.
     * Reject only geometry far below the road; overhead bridges and towers
     * cross the track view from above and must still be hidden. */
    if(road_y-pos[1]>60.0f)return FALSE;
    /* The road is about 12 m wide. Ordinary buildings get a narrow band to
     * avoid side pop-in; track arches and overhead structures pass a wider
     * `extra` allowance because their origin sits outside the road. */
    float limit=(RACE_TRACK_HALF_WIDTH+4.0f+extra)/(z*scale);
    return fabsf(sx-tx)<=limit+pad;
}
static BOOL race_occluder_screen_hit(const float *pos,float pad){
    return race_occluder_screen_hit_extra(pos,pad,0.0f);
}
/* Track arches and overhead structures (types 11/12) usually originate beside
 * or above the road even though the structure spans it. Use a wider lateral
 * band for them only; ordinary buildings keep the narrow screen corridor. */
/* Query elGraphicsDevice::getModelExtents (vtable +64, RVA 0x80d408) — the
 * exact same call gaTrackStrip uses at spawn time — and cache per model token. */
static BOOL race_occluder_model_extents(BYTE *base,void *visual,float *size_out,float *center_out){
    if(!base||!visual||!readable(visual,88))return FALSE;
    DWORD token=*(DWORD *)((BYTE *)visual+36);
    if(!token)return FALSE;
    for(unsigned i=0;i<race_model_extent_count;i++){
        if(race_model_extents[i].token==token){
            if(!race_model_extents[i].valid)return FALSE;
            memcpy(size_out,race_model_extents[i].size,sizeof(float)*3);
            memcpy(center_out,race_model_extents[i].center,sizeof(float)*3);
            return TRUE;
        }
    }
    if(!readable(base+0x80d408,4))return FALSE;
    void *gfx=*(void **)(base+0x80d408);
    if(!gfx||!readable(gfx,4))return FALSE;
    void **vtable=*(void ***)gfx;
    if(!vtable||!readable(vtable,68))return FALSE;
    RaceModelExtents query=(RaceModelExtents)vtable[16];
    if(!query)return FALSE;
    float size[3]={0,0,0},center[3]={0,0,0};
    BOOL ok=query(gfx,(BYTE *)visual+36,size,center,1)!=0
        &&isfinite(size[0])&&isfinite(size[1])&&isfinite(size[2])
        &&isfinite(center[0])&&isfinite(center[1])&&isfinite(center[2])
        &&size[0]>0.05f&&size[0]<2000.0f
        &&size[1]>0.05f&&size[1]<2000.0f
        &&size[2]>0.05f&&size[2]<2000.0f;
    if(race_model_extent_count<RACE_MODEL_EXTENT_CACHE_MAX){
        RaceModelExtentEntry *e=&race_model_extents[race_model_extent_count++];
        e->token=token;e->valid=ok;
        memcpy(e->size,size,sizeof(size));
        memcpy(e->center,center,sizeof(center));
    }
    if(ok&&!race_model_extents_announced){
        race_model_extents_announced=TRUE;
        char msg[200];
        snprintf(msg,sizeof(msg),"Occluder model extents active: token=0x%lx size=(%.1f,%.1f,%.1f) center=(%.1f,%.1f,%.1f).",
            (unsigned long)token,size[0],size[1],size[2],center[0],center[1],center[2]);
        log_line(msg);
    }
    if(!ok)return FALSE;
    memcpy(size_out,size,sizeof(size));
    memcpy(center_out,center,sizeof(center));
    return TRUE;
}
/* Exact 3D oriented bounding box vs road-polyline segment test. Uses the
 * visual's 3x4 world matrix at +40 and the model's exact local size/center,
 * expanded by the playable road half-width and car/camera vertical clearance.
 * View-independent: roadside buildings that clear the track never pop. */
static BOOL race_occluder_obb_hit(const float *m,const float *size,const float *center,float pad){
    if(!race_hide_occluders||!race_occluder_pose_valid||!m||!size||!center||!race_occluder_track_count)return FALSE;
    float ax[3]={m[0],m[1],m[2]},ay[3]={m[3],m[4],m[5]},az[3]={m[6],m[7],m[8]};
    float lx=sqrtf(ax[0]*ax[0]+ax[1]*ax[1]+ax[2]*ax[2]);
    float ly=sqrtf(ay[0]*ay[0]+ay[1]*ay[1]+ay[2]*ay[2]);
    float lz=sqrtf(az[0]*az[0]+az[1]*az[1]+az[2]*az[2]);
    if(!(lx>0.0001f&&ly>0.0001f&&lz>0.0001f))return FALSE;
    float c[3];
    for(int k=0;k<3;k++){
        c[k]=m[9+k]+ax[k]*center[0]+ay[k]*center[1]+az[k]*center[2];
        ax[k]/=lx;ay[k]/=ly;az[k]/=lz;
    }
    float hx=size[0]*0.5f*lx+RACE_TRACK_HALF_WIDTH+pad;
    float hy=size[1]*0.5f*ly+6.0f+pad;
    float hz=size[2]*0.5f*lz+RACE_TRACK_HALF_WIDTH+pad;
    float half[3]={hx,hy,hz};
    for(unsigned i=0;i<race_occluder_track_count;i++){
        float p0[3]={race_occluder_track[i][0],race_occluder_track[i][1]+2.5f,race_occluder_track[i][2]};
        float p1[3]={p0[0],p0[1],p0[2]};
        if(i+1<race_occluder_track_count){
            p1[0]=race_occluder_track[i+1][0];
            p1[1]=race_occluder_track[i+1][1]+2.5f;
            p1[2]=race_occluder_track[i+1][2];
        }
        float d0[3]={p0[0]-c[0],p0[1]-c[1],p0[2]-c[2]};
        float d1[3]={p1[0]-c[0],p1[1]-c[1],p1[2]-c[2]};
        float a[3]={d0[0]*ax[0]+d0[1]*ax[1]+d0[2]*ax[2],d0[0]*ay[0]+d0[1]*ay[1]+d0[2]*ay[2],d0[0]*az[0]+d0[1]*az[1]+d0[2]*az[2]};
        float b[3]={d1[0]*ax[0]+d1[1]*ax[1]+d1[2]*ax[2],d1[0]*ay[0]+d1[1]*ay[1]+d1[2]*ay[2],d1[0]*az[0]+d1[1]*az[1]+d1[2]*az[2]};
        float tmin=0.0f,tmax=1.0f;
        BOOL hit=TRUE;
        for(int axis=0;axis<3;axis++){
            float seg=b[axis]-a[axis];
            if(fabsf(seg)<0.0001f){
                if(a[axis]<-half[axis]||a[axis]>half[axis]){hit=FALSE;break;}
            }else{
                float t0=(-half[axis]-a[axis])/seg;
                float t1=(half[axis]-a[axis])/seg;
                if(t0>t1){float tmp=t0;t0=t1;t1=tmp;}
                if(t0>tmin)tmin=t0;
                if(t1<tmax)tmax=t1;
                if(tmin>tmax){hit=FALSE;break;}
            }
        }
        if(hit)return TRUE;
    }
    return FALSE;
}
static BOOL race_occluder_visual_hit(BYTE *base,void *visual,float pad){
    if(!visual||!readable(visual,132))return FALSE;
    float size[3],center[3];
    if(race_occluder_model_extents(base,visual,size,center))
        return race_occluder_obb_hit((const float *)((BYTE *)visual+40),size,center,pad);
    float *pos=(float *)((BYTE *)visual+76);
    return race_occluder_track_hit(pos,3.0f,pad,60.0f);
}
static __attribute__((unused)) BOOL race_occluder_structure_hit(const float *pos,float pad){
    return pos&&(race_occluder_track_hit(pos,30.0f,pad,80.0f)||race_occluder_screen_hit_extra(pos,pad,24.0f));
}
static void race_occluder_build_camera(BYTE *base){
    race_occluder_camera_valid=FALSE;
    if(!base)return;
    void *camera=race_photo_final_camera(base,NULL);
    if(!camera||!readable(camera,116))return;
    float *m=(float *)((BYTE *)camera+68);
    for(int i=0;i<3;i++){
        race_occluder_camera_right[i]=m[i];
        race_occluder_camera_fwd[i]=m[6+i];
    }
    float length=race_occluder_camera_fwd[0]*race_occluder_camera_fwd[0]+race_occluder_camera_fwd[1]*race_occluder_camera_fwd[1]+race_occluder_camera_fwd[2]*race_occluder_camera_fwd[2];
    if(!(length>0.0001f))return;
    length=sqrtf(length);
    for(int i=0;i<3;i++)race_occluder_camera_fwd[i]/=length;
    length=race_occluder_camera_right[0]*race_occluder_camera_right[0]+race_occluder_camera_right[1]*race_occluder_camera_right[1]+race_occluder_camera_right[2]*race_occluder_camera_right[2];
    if(!(length>0.0001f))return;
    length=sqrtf(length);
    for(int i=0;i<3;i++)race_occluder_camera_right[i]/=length;
    race_occluder_camera_pos[0]=m[9];race_occluder_camera_pos[1]=m[10];race_occluder_camera_pos[2]=m[11];
    float fov=*((float *)((BYTE *)camera+48));
    if(fov>=20.0f&&fov<=120.0f)race_occluder_camera_fov=fov;
    race_occluder_camera_valid=TRUE;
}
/* Keep an occluder hidden for a short time after the last fresh hit. The
 * camera and screen position jitter at the corridor edge; without a hold the
 * same building toggles every frame. */
static void race_occluder_prune(unsigned now){
    unsigned out=0;
    for(unsigned i=0;i<race_occluder_held_count;i++){
        if(now<race_occluder_held_until[i]){
            if(out!=i){race_occluder_held_visual[out]=race_occluder_held_visual[i];race_occluder_held_until[out]=race_occluder_held_until[i];}
            out++;
        }
    }
    race_occluder_held_count=out;
}
static BOOL race_occluder_held(void *visual,unsigned now){
    if(!visual)return FALSE;
    for(unsigned i=0;i<race_occluder_held_count;i++)
        if(race_occluder_held_visual[i]==visual&&now<race_occluder_held_until[i])return TRUE;
    return FALSE;
}
static void race_occluder_hold(void *visual,unsigned now){
    if(!visual)return;
    for(unsigned i=0;i<race_occluder_held_count;i++){
        if(race_occluder_held_visual[i]==visual){race_occluder_held_until[i]=now+RACE_OCCLUDER_HOLD_FRAMES;return;}
    }
    unsigned slot=race_occluder_held_count;
    if(slot>=RACE_OCCLUDER_HOLD_MAX){
        slot=0;for(unsigned i=1;i<race_occluder_held_count;i++)if(race_occluder_held_until[i]<race_occluder_held_until[slot])slot=i;
    }else race_occluder_held_count++;
    race_occluder_held_visual[slot]=visual;
    race_occluder_held_until[slot]=now+RACE_OCCLUDER_HOLD_FRAMES;
}
static void race_occluder_clear(void){race_occluder_held_count=0;race_model_extent_count=0;race_model_extents_announced=FALSE;}
/* Locate the player's actual block index from the captured 3D road chunks.
 * Dividing travel distance by average block length drifts hundreds of blocks
 * ahead of the car on long tracks, which shifted the entire occluder polyline
 * off the player's road. Match 3D distance + travel direction instead, using
 * the distance estimate only as a gentle tie-breaker where two loops cross. */
static int race_occluder_locate_block(int estimate){
    if(!race_occluder_pose_valid||!race_culling_road_chunk_count)return estimate;
    int best_block=estimate;
    float best_score=1e30f;
    float best_dist2=1e30f;
    for(unsigned i=0;i<race_culling_road_chunk_count;i++){
        RaceRoadChunk *chunk=&race_culling_road_chunks[i];
        if(!chunk->strip||!chunk->sample_count)continue;
        unsigned count=chunk->sample_count;
        for(unsigned s=0;s<count;s++){
            if(!race_occluder_sample_valid(chunk->samples[s]))continue;
            float dx=chunk->samples[s][0]-race_occluder_pos[0];
            float dy=chunk->samples[s][1]-race_occluder_pos[1];
            float dz=chunk->samples[s][2]-race_occluder_pos[2];
            float dist2=dx*dx+dy*dy+dz*dz;
            float penalty=0.0f;
            /* Disambiguate opposite-direction crossings using the chunk tangent. */
            unsigned a=s>0?s-1:s,b=s+1<count?s+1:s;
            if(a!=b&&race_occluder_sample_valid(chunk->samples[a])&&race_occluder_sample_valid(chunk->samples[b])){
                float tx=chunk->samples[b][0]-chunk->samples[a][0];
                float ty=chunk->samples[b][1]-chunk->samples[a][1];
                float tz=chunk->samples[b][2]-chunk->samples[a][2];
                float tlen=sqrtf(tx*tx+ty*ty+tz*tz);
                if(tlen>0.01f){
                    float dot=(tx*race_occluder_fwd[0]+ty*race_occluder_fwd[1]+tz*race_occluder_fwd[2])/tlen;
                    if(dot<0.0f)penalty+=2500.0f;
                }
            }
            int span=chunk->end_block-chunk->start_block;
            int block=count>1?chunk->start_block+(int)((span*(int)s)/(int)(count-1)):chunk->start_block+span/2;
            if(estimate>=0){
                float db=(float)(block-estimate);
                penalty+=0.00005f*db*db;
            }
            float score=dist2+penalty;
            if(score<best_score){best_score=score;best_dist2=dist2;best_block=block;}
        }
    }
    return best_dist2<10000.0f?best_block:estimate;
}
/* Collect the current road's centre line from the captured chunks. Only the
 * player's block window is used, so a foreign loop is not included as "the
 * road" and cannot keep itself visible. */
static void race_occluder_build_track(void){
    race_occluder_track_count=0;
    if(!race_hide_occluders||!race_occluder_pose_valid)return;
    if(race_occluder_block>=0){
        /* With the exact 3D-matched block, 24 blocks (~96 m) behind covers any
         * building the car is driving through without pulling distant behind
         * loops into the polyline, and 80 blocks (~320 m) covers the road ahead. */
        int min=race_occluder_block-24,max=race_occluder_block+80;
        for(unsigned i=0;i<race_culling_road_chunk_count&&race_occluder_track_count<RACE_TRACK_POINT_MAX;i++){
            RaceRoadChunk *chunk=&race_culling_road_chunks[i];
            if(!chunk->strip||!chunk->sample_count)continue;
            if(chunk->end_block<min||chunk->start_block>max)continue;
            for(unsigned s=0;s<chunk->sample_count&&race_occluder_track_count<RACE_TRACK_POINT_MAX;s++){
                if(!race_occluder_sample_valid(chunk->samples[s]))continue;
                memcpy(race_occluder_track[race_occluder_track_count++],chunk->samples[s],sizeof(float)*3);
            }
        }
        /* The distance estimate can overshoot the last block at the finish, so
         * the window can miss every chunk. Fall back to the nearest chunks by
         * block distance, not a straight line: the final road may still curve. */
        if(!race_occluder_track_count){
            BOOL fallback=TRUE;
            unsigned best=0;int best_gap=0x7fffffff;
            for(unsigned i=0;i<race_culling_road_chunk_count;i++){
                RaceRoadChunk *chunk=&race_culling_road_chunks[i];
                if(!chunk->strip||!chunk->sample_count)continue;
                int gap=race_occluder_block<chunk->start_block?chunk->start_block-race_occluder_block:
                        race_occluder_block>=chunk->end_block?race_occluder_block-chunk->end_block:0;
                if(gap<best_gap){best_gap=gap;best=i;}
            }
            unsigned from=best>0?best-1:0,to=best+1<race_culling_road_chunk_count?best+1:best;
            for(unsigned i=from;i<=to&&race_occluder_track_count<RACE_TRACK_POINT_MAX;i++){
                RaceRoadChunk *chunk=&race_culling_road_chunks[i];
                if(!chunk->strip||!chunk->sample_count)continue;
                for(unsigned s=0;s<chunk->sample_count&&race_occluder_track_count<RACE_TRACK_POINT_MAX;s++){
                    if(!race_occluder_sample_valid(chunk->samples[s]))continue;
                    memcpy(race_occluder_track[race_occluder_track_count++],chunk->samples[s],sizeof(float)*3);
                }
            }
            /* The nearest chunks are ahead of the car; anchor the polyline at
             * the player so the first segment follows the actual view line. */
            if(fallback&&race_occluder_track_count&&race_occluder_track_count<RACE_TRACK_POINT_MAX){
                memmove(&race_occluder_track[1],&race_occluder_track[0],sizeof(float)*3*race_occluder_track_count);
                race_occluder_track[0][0]=race_occluder_pos[0];
                race_occluder_track[0][1]=race_occluder_pos[1];
                race_occluder_track[0][2]=race_occluder_pos[2];
                race_occluder_track_count++;
            }
        }
        /* The samples now bracket the car, so the segment between the last
         * behind sample and the first ahead sample is the view line through the
         * player; no synthetic point is needed. */
    }
    if(!race_occluder_track_count){
        static const float ahead[]={-80.0f,-40.0f,0.0f,20.0f,50.0f,100.0f,200.0f};
        for(unsigned i=0;i<7;i++){
            race_occluder_track[i][0]=race_occluder_pos[0]+race_occluder_fwd[0]*ahead[i];
            race_occluder_track[i][1]=race_occluder_pos[1]+race_occluder_fwd[1]*ahead[i];
            race_occluder_track[i][2]=race_occluder_pos[2]+race_occluder_fwd[2]*ahead[i];
        }
        race_occluder_track_count=7;
    }
}
static float race_occluder_bbox_distance(const RaceRoadChunk *chunk){
    float sum=0.0f;
    for(int k=0;k<3;k++){
        float v=race_occluder_pos[k];
        if(v<chunk->lo[k]){float d=chunk->lo[k]-v;sum+=d*d;}
        else if(v>chunk->hi[k]){float d=v-chunk->hi[k];sum+=d*d;}
    }
    return sqrtf(sum);
}
static void race_culling_hide_visual(void *visual,BOOL building){
    if(!visual||!readable(visual,132))return;
    *((BYTE *)visual+20)=0;
    *((DWORD *)((BYTE *)visual+128))=0;
    if(race_culling_visual)race_culling_visual(visual,0);
    if(building)race_occluder_buildings++;else race_occluder_blocks++;
}
/* Type 13 strips that stay native still need their on-road buildings hidden;
 * this path never forces the remaining buildings. */
static void race_culling_building_occluders(BYTE *base,BYTE *strip){
    if(!race_hide_occluders||!readable(strip,424))return;
    BYTE *blocks=*(BYTE **)(strip+152),*end=*(BYTE **)(strip+156);
    void **visuals=*(void ***)(strip+164);
    if(!blocks||!end||end<blocks||(size_t)(end-blocks)>10000*88||((size_t)(end-blocks)%88)||!visuals||!readable(visuals,4))return;
    for(BYTE *block=blocks;block<end;block+=88){
        int index=*((int *)(block+80));
        if(index<0||index>=10000)continue;
        void *visual=*((void **)((BYTE *)visuals+index*4));
        if(!visual||!readable(visual,132))continue;
        float pad=*((BYTE *)visual+20)==0?1.5f:0.0f;
        BOOL hit=race_occluder_visual_hit(base,visual,pad);
        BOOL held=race_occluder_held(visual,race_culling_frames);
        if(hit)race_occluder_hold(visual,race_culling_frames);
        if(hit||held)race_culling_hide_visual(visual,TRUE);
    }
}

/* Chunk extents and triangle bucketing for the road split. The extended
 * chunk is chunk_verts+overlap wide, less than twice the stride, so a
 * triangle can only fall inside the one or two adjacent chunks whose
 * [ext_start, ext_end) contains [lo, hi]. This replaces the per-chunk scan
 * over every triangle with two linear passes over the triangle list. */
static unsigned race_road_chunk_bounds(int vertex_start,int vertex_end,unsigned used,unsigned limit,unsigned *ext_start,unsigned *ext_end){
    unsigned chunks=0;
    if(limit>RACE_ROAD_CHUNK_MAX)limit=RACE_ROAD_CHUNK_MAX;
    for(unsigned start=(unsigned)vertex_start;start<(unsigned)vertex_end&&chunks<limit;start+=RACE_ROAD_CHUNK_STRIDE){
        unsigned end=start+RACE_ROAD_CHUNK_VERTS;
        if(end>(unsigned)vertex_end)end=(unsigned)vertex_end;
        unsigned begin=start>RACE_ROAD_CHUNK_OVERLAP?start-RACE_ROAD_CHUNK_OVERLAP:0;
        unsigned finish=end+RACE_ROAD_CHUNK_OVERLAP;
        if(finish>used)finish=used;
        ext_start[chunks]=begin;ext_end[chunks]=finish;chunks++;
    }
    return chunks;
}
static unsigned race_road_chunk_span(int vertex_start,int lo,int hi,unsigned chunks,const unsigned *ext_start,const unsigned *ext_end,unsigned out[2]){
    if(lo<0||!chunks)return 0;
    long long offset=(long long)lo+(long long)RACE_ROAD_CHUNK_OVERLAP-(long long)vertex_start;
    long long last=offset<=0?0:offset/(long long)RACE_ROAD_CHUNK_STRIDE;
    if(last>(long long)chunks-1)last=(long long)chunks-1;
    unsigned found=0;
    for(long long chunk=last-1;chunk<=last;chunk++){
        if(chunk<0||chunk>=(long long)chunks)continue;
        if(lo>=(int)ext_start[chunk]&&hi<(int)ext_end[chunk])out[found++]=(unsigned)chunk;
    }
    return found;
}
static unsigned race_road_chunk_count_triangles(int vertex_start,unsigned chunks,const unsigned *ext_start,const unsigned *ext_end,const BYTE *ctb,unsigned total_tris,unsigned *counts,unsigned *offsets){
    for(unsigned n=0;n<chunks;n++)counts[n]=0;
    for(unsigned t=0;t<total_tris;t++){
        const int *tri=(const int *)(ctb+(size_t)t*12);
        int lo=tri[0],hi=tri[0];
        if(tri[1]<lo)lo=tri[1];if(tri[1]>hi)hi=tri[1];
        if(tri[2]<lo)lo=tri[2];if(tri[2]>hi)hi=tri[2];
        unsigned hit[2];
        unsigned found=race_road_chunk_span(vertex_start,lo,hi,chunks,ext_start,ext_end,hit);
        for(unsigned n=0;n<found;n++)counts[hit[n]]++;
    }
    unsigned total=0;
    for(unsigned n=0;n<chunks;n++){offsets[n]=total;total+=counts[n];}
    return total;
}
static void race_road_chunk_fill_triangles(int vertex_start,unsigned chunks,const unsigned *ext_start,const unsigned *ext_end,const BYTE *ctb,unsigned total_tris,const unsigned *offsets,unsigned *cursor,unsigned *bucket){
    memcpy(cursor,offsets,chunks*sizeof(unsigned));
    for(unsigned t=0;t<total_tris;t++){
        const int *tri=(const int *)(ctb+(size_t)t*12);
        int lo=tri[0],hi=tri[0];
        if(tri[1]<lo)lo=tri[1];if(tri[1]>hi)hi=tri[1];
        if(tri[2]<lo)lo=tri[2];if(tri[2]>hi)hi=tri[2];
        unsigned hit[2];
        unsigned found=race_road_chunk_span(vertex_start,lo,hi,chunks,ext_start,ext_end,hit);
        for(unsigned n=0;n<found;n++)bucket[cursor[hit[n]]++]=t;
    }
}
static void race_culling_road_chunks_split(BYTE *base,BYTE *main,BYTE *capture_custom,int vertex_start,int vertex_end,int master_total,void *node){
    (void)base;
    if(!race_culling_strip_ctor||!capture_custom||master_total<=0)return;
    BYTE *main_custom=*(BYTE **)(main+256);
    if(!main_custom||!readable(main_custom,180)){
        log_line("Road chunks skipped: live road visual is not readable.");
        return;
    }
    BYTE *cvb=*(BYTE **)(capture_custom+156),*cve=*(BYTE **)(capture_custom+160);
    BYTE *ctb=*(BYTE **)(capture_custom+168),*cte=*(BYTE **)(capture_custom+172);
    if(!cvb||!cve||cve<cvb||!ctb||!cte||cte<ctb){
        log_line("Road chunks skipped: capture mesh is not readable.");
        return;
    }
    unsigned total_verts=(unsigned)((cve-cvb)/40);
    unsigned used=(unsigned)master_total*9;
    if(used>total_verts)used=total_verts;
    unsigned total_tris=(unsigned)((cte-ctb)/12);
    if(vertex_start<0)vertex_start=0;
    if(vertex_end>(int)used)vertex_end=(int)used;
    if(vertex_start>=vertex_end)return;
    unsigned ext_start[RACE_ROAD_CHUNK_MAX],ext_end[RACE_ROAD_CHUNK_MAX];
    unsigned counts[RACE_ROAD_CHUNK_MAX],offsets[RACE_ROAD_CHUNK_MAX],cursor[RACE_ROAD_CHUNK_MAX];
    unsigned chunks=race_road_chunk_bounds(vertex_start,vertex_end,used,RACE_ROAD_CHUNK_MAX-race_culling_road_chunk_count,ext_start,ext_end);
    unsigned *bucket=NULL;
    if(chunks){
        unsigned total=race_road_chunk_count_triangles(vertex_start,chunks,ext_start,ext_end,ctb,total_tris,counts,offsets);
        if(total){
            bucket=(unsigned*)VirtualAlloc(NULL,(size_t)total*sizeof(unsigned),MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
            if(bucket)race_road_chunk_fill_triangles(vertex_start,chunks,ext_start,ext_end,ctb,total_tris,offsets,cursor,bucket);
            else{log_line("Road chunks skipped: triangle index allocation failed.");chunks=0;}
        }
    }
    unsigned added=0;
    for(unsigned j=0;j<chunks;j++){
        unsigned nt=counts[j];
        if(!nt)continue;
        unsigned chunk_start=ext_start[j],chunk_end=ext_end[j];
        BYTE *extra=(BYTE *)VirtualAlloc(NULL,424,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
        if(!extra)break;
        if(!race_culling_strip_ctor(extra,0))continue;
        void *body=*(void **)(extra+264);
        if(body&&race_culling_set_collision)race_culling_set_collision(body,0);
        /* Position this chunk's rail/sign visuals over its block range. */
        memcpy(extra+64,main+64,72);
        memcpy(extra+136,main+136,12);
        memcpy(extra+216,main+216,16);
        int start_block=(int)(chunk_start/9);
        int end_block=(int)(chunk_end/9);
        *((int *)(extra+56))=start_block;
        *((int *)(extra+48))=0;
        float chunk_progress=master_total>0?(float)end_block/(float)master_total:0.0f;
        if(chunk_progress>1.0f)chunk_progress=1.0f;
        race_culling_strip_tick(extra,1,0,chunk_progress,node);
        BYTE *custom=*(BYTE **)(extra+256);
        if(!custom||!readable(custom,180))continue;
        memcpy(custom+32,main_custom+32,16);
        if(readable(main_custom+152,4))*(DWORD *)(custom+152)=*(DWORD *)(main_custom+152);
        unsigned vcount=chunk_end-chunk_start;
        BYTE *vbuf=race_culling_operator_new?(BYTE *)race_culling_operator_new((size_t)vcount*40):NULL;
        BYTE *tbuf=race_culling_operator_new?(BYTE *)race_culling_operator_new((size_t)nt*2*12):NULL;
        if(!vbuf||!tbuf)continue;
        memcpy(vbuf,cvb+(size_t)chunk_start*40,(size_t)vcount*40);
        unsigned k=0;
        for(unsigned q=0;q<nt;q++){
            unsigned t=bucket[offsets[j]+q];
            int *tri=(int *)(ctb+(size_t)t*12);
            int a=tri[0],b=tri[1],c=tri[2];
            /* Keep the original face and add the reversed one so the chunk is
             * visible from below (the source road mesh is single-sided). */
            int *dst=(int *)(tbuf+(size_t)(k*2)*12);
            dst[0]=a-(int)chunk_start;
            dst[1]=b-(int)chunk_start;
            dst[2]=c-(int)chunk_start;
            dst=(int *)(tbuf+(size_t)(k*2+1)*12);
            dst[0]=a-(int)chunk_start;
            dst[1]=c-(int)chunk_start;
            dst[2]=b-(int)chunk_start;
            k++;
        }
        *(BYTE **)(custom+156)=vbuf;
        *(BYTE **)(custom+160)=vbuf+(size_t)vcount*40;
        *(BYTE **)(custom+164)=vbuf+(size_t)vcount*40;
        *(BYTE **)(custom+168)=tbuf;
        *(BYTE **)(custom+172)=tbuf+(size_t)nt*2*12;
        *(BYTE **)(custom+176)=tbuf+(size_t)nt*2*12;
        if(race_culling_context_dirty){
            BOOL have_next=readable(custom+12,4);
            DWORD next=have_next?*(DWORD *)(custom+12):0;
            if(have_next)*(DWORD *)(custom+12)=0;
            race_culling_context_dirty(custom);
            if(have_next)*(DWORD *)(custom+12)=next;
        }
        race_culling_force_custom(extra,1);
        RaceRoadChunk *chunk=&race_culling_road_chunks[race_culling_road_chunk_count];
        chunk->strip=extra;chunk->start_block=start_block;chunk->end_block=end_block;
        chunk->lo[0]=chunk->lo[1]=chunk->lo[2]=1e30f;
        chunk->hi[0]=chunk->hi[1]=chunk->hi[2]=-1e30f;
        for(unsigned vi=0;vi<vcount;vi++){
            float *v=(float *)(vbuf+(size_t)vi*40);
            for(int k=0;k<3;k++){if(v[k]<chunk->lo[k])chunk->lo[k]=v[k];if(v[k]>chunk->hi[k])chunk->hi[k]=v[k];}
        }
        /* Keep a few centre-line samples per chunk. The chunk AABB is too
         * coarse to tell a crossing from a parallel track; these samples are
         * used by the occluder test. */
        unsigned groups=vcount<RACE_ROAD_CHUNK_SAMPLES?vcount:RACE_ROAD_CHUNK_SAMPLES;
        chunk->sample_count=groups;
        for(unsigned g=0;g<groups;g++){
            unsigned a=(unsigned)((size_t)g*vcount/groups),b=(unsigned)((size_t)(g+1)*vcount/groups);
            float sum[3]={0.0f,0.0f,0.0f};
            for(unsigned vi=a;vi<b;vi++){
                float *v=(float *)(vbuf+(size_t)vi*40);
                sum[0]+=v[0];sum[1]+=v[1];sum[2]+=v[2];
            }
            unsigned n=b>a?b-a:1;
            chunk->samples[g][0]=sum[0]/(float)n;
            chunk->samples[g][1]=sum[1]/(float)n;
            chunk->samples[g][2]=sum[2]/(float)n;
        }
        char detail[200];snprintf(detail,sizeof(detail),"Road chunk %u exact verts=%u..%u tris=%u cursor=%d.",
            race_culling_road_chunk_count,chunk_start,chunk_end,nt*2,extra?*((int *)(extra+56)):0);log_line(detail);
        race_culling_road_chunk_count++;added++;
    }
    if(bucket)VirtualFree(bucket,0,MEM_RELEASE);
    char detail[180];snprintf(detail,sizeof(detail),"Road chunks built: range=%d..%d total_blocks=%d added=%u all=%u.",
        vertex_start,vertex_end,master_total,added,race_culling_road_chunk_count);log_line(detail);
}
/* A captured chunk can contain zero padding vertices. A zero sample would
 * sit at the world origin and poison every distance/interpolation test, so
 * never let one into the occluder polyline. */
static BOOL race_occluder_sample_valid(const float *p){
    if(!p)return FALSE;
    if(!isfinite(p[0])||!isfinite(p[1])||!isfinite(p[2]))return FALSE;
    return fabsf(p[0])+fabsf(p[1])+fabsf(p[2])>0.01f;
}
/* The road segment used to build the occluder polyline must never be hidden:
 * it is the surface under and immediately ahead of the car. */
static BOOL race_chunk_near_player(const RaceRoadChunk *chunk,int block){
    return chunk&&block>=0&&chunk->end_block>block-160&&chunk->start_block<block+160;
}
/* Only hide a crossing loop that is well ahead of the car. A loop inside the
 * near view is the road the car is about to drive on; hiding it removed the
 * surface in front of the player. */
static BOOL race_chunk_should_hide(const RaceRoadChunk *chunk,int block,float distance,BOOL crosses){
    if(!chunk||block<0||!crosses||race_chunk_near_player(chunk,block))return FALSE;
    int gap=block<chunk->start_block?chunk->start_block-block:
            block>=chunk->end_block?block-chunk->end_block:0;
    return gap>160&&distance>180.0f&&distance<600.0f;
}
static void race_culling_road_chunks_apply(void){
    /* Hiding a chunk that is actually part of the player's road removes the
     * surface under the car. Foreign-road hiding is opt-in until a chunk can
     * be proven non-playable. */
    BOOL gate=race_hide_foreign_road&&race_hide_occluders&&race_occluder_pose_valid&&race_occluder_block>=0;
    unsigned nearest=~0u;float nearest_distance=1e30f;BOOL current=FALSE;
    if(gate)for(unsigned i=0;i<race_culling_road_chunk_count;i++){
        RaceRoadChunk *chunk=&race_culling_road_chunks[i];
        if(!chunk->strip)continue;
        if(race_occluder_block>=chunk->start_block&&race_occluder_block<chunk->end_block)current=TRUE;
        float distance=race_occluder_bbox_distance(chunk);
        if(distance<nearest_distance){nearest_distance=distance;nearest=i;}
    }
    /* The block index is an average-distance mapping. If it does not land in
     * any chunk, do not risk hiding the surface under the car; leave the road
     * visible and let the building/block pass run. */
    if(!current)gate=FALSE;
    for(unsigned i=0;i<race_culling_road_chunk_count;i++){
        RaceRoadChunk *chunk=&race_culling_road_chunks[i];
        if(!chunk->strip)continue;
        BOOL hide=FALSE;
        if(gate){
            int gap=race_occluder_block<chunk->start_block?chunk->start_block-race_occluder_block:
                    race_occluder_block>=chunk->end_block?race_occluder_block-chunk->end_block:0;
            float distance=race_occluder_bbox_distance(chunk);
            BOOL crosses=FALSE;
            if(gap>160&&distance>180.0f&&distance<600.0f&&chunk->sample_count){
                BYTE *custom=readable(chunk->strip+256,4)?*(BYTE **)(chunk->strip+256):NULL;
                float pad=custom&&readable(custom,180)&&*((BYTE *)custom+20)==0?3.0f:0.0f;
                for(unsigned s=0;s<chunk->sample_count;s++){
                    if(race_occluder_track_hit(chunk->samples[s],0.5f,pad,40.0f)){crosses=TRUE;break;}
                }
            }
            BOOL protect=gap==0||i==nearest||distance<2.0f||race_chunk_near_player(chunk,race_occluder_block);
            if(!protect&&race_chunk_should_hide(chunk,race_occluder_block,distance,crosses))hide=TRUE;
        }
        if(hide)race_occluder_chunks++;
        race_culling_force_custom(chunk->strip,hide?0:1);
    }
}

/* A chunk owns its mesh buffers but not a game object, so hide it and return
 * the two large allocations when the race manager changes. Leaving them made
 * every prewarm leak the previous track's road chunks. */
static void race_culling_road_chunk_release(RaceRoadChunk *chunk){
    BYTE *strip=chunk?chunk->strip:NULL;
    if(chunk)chunk->strip=NULL;
    if(!strip||!readable(strip,424))return;
    BYTE *custom=*(BYTE **)(strip+256);
    if(!custom||!readable(custom,180))return;
    *((BYTE *)custom+20)=0;
    BYTE *vertices=*(BYTE **)(custom+156),*triangles=*(BYTE **)(custom+168);
    *(BYTE **)(custom+156)=NULL;
    *(BYTE **)(custom+160)=NULL;
    *(BYTE **)(custom+164)=NULL;
    *(BYTE **)(custom+168)=NULL;
    *(BYTE **)(custom+172)=NULL;
    *(BYTE **)(custom+176)=NULL;
    if(race_culling_operator_delete){
        if(vertices)race_culling_operator_delete(vertices);
        if(triangles)race_culling_operator_delete(triangles);
    }
}

static void race_culling_prewarm(BYTE *base){
    if(!race_culling_enabled||!race_track_pool_relocated||!race_culling_strip_tick||!race_culling_back_node
        ||!readable(base+0x7dce7c,4))return;
    void *manager=*(void **)(base+0x7dce7c);
    if(!readable(manager,2728))return;
    void **begin=*(void ***)((BYTE *)manager+2720),**end=*(void ***)((BYTE *)manager+2724);
    if(!begin||!end||end<begin||(size_t)((BYTE *)end-(BYTE *)begin)>256*sizeof(void *))return;
    /* The track manager is a singleton reused by the menu preview and the
     * race, so the manager pointer alone is not enough: a short preview track
     * would leave its 720-block chunks in place for a 5000-block race. Each
     * gaTrackManager.load creates new gaTrackStrip objects, so key the cache on
     * the live type-0 strip too. */
    BYTE *road=NULL;
    for(void **item=begin;item<end;item++){
        BYTE *strip=(BYTE *)*item;
        if(readable(strip,424)&&*((int *)(strip+212))==0){road=strip;break;}
    }
    /* A short preview can reuse the same strip object, so also key on the
     * generated track length; the full race regenerates a longer track. */
    float track_len=0.0f;
    if(readable(base+0x7dc750,4)){
        BYTE *gen=*(BYTE **)(base+0x7dc750);
        if(gen&&readable(gen,288))track_len=*((float *)(gen+280));
    }
    float delta=track_len-race_culling_prewarm_track_len;
    if(delta<0.0f)delta=-delta;
    BOOL same_length=!(track_len>0.001f&&race_culling_prewarm_track_len>0.001f)||delta<0.5f;
    if(!road||(manager==race_culling_prewarm_done&&road==race_culling_prewarm_road&&same_length))return;
    race_track_block_total=0;
    if(!readable(base+0x7d5930,4))return;
    void *players=*(void **)(base+0x7d5930);
    if(!readable(players,52))return;
    void *list=*(void **)((BYTE *)players+48);
    if(!readable(list,4))return;
    void *local=*(void **)list;
    if(!readable(local,8))return;
    void *tracker=*(void **)((BYTE *)local+4);
    if(!readable(tracker,124))return;
    void *node=race_culling_back_node(tracker,NULL,NULL);
    if(!node)return;

    unsigned small=0;
    for(void **item=begin;item<end;item++){
        BYTE *strip=(BYTE *)*item;
        if(!readable(strip,424))continue;
        int type=*((int *)(strip+212));
        if(type!=8&&type!=9)continue;
        void **pool_begin=*(void ***)(strip+164),**pool_end=*(void ***)(strip+168);
        unsigned pool=pool_begin&&pool_end&&pool_end>=pool_begin?(unsigned)(pool_end-pool_begin):0;
        if(pool<(unsigned)race_retention_pool)small++;
    }
    if(small){
        char detail[160];snprintf(detail,sizeof(detail),"Track prewarm skipped: %u large strips still have a small pool.",small);log_line(detail);
        return;
    }
    if(race_culling_road_chunk_count){
        for(unsigned i=0;i<race_culling_road_chunk_count;i++)race_culling_road_chunk_release(&race_culling_road_chunks[i]);
        char detail[160];snprintf(detail,sizeof(detail),"Track prewarm reset: released %u chunks for a new track.",race_culling_road_chunk_count);log_line(detail);
        race_culling_road_chunk_count=0;
    }
    race_occluder_clear();

    float total=*((float *)((BYTE *)tracker+116)),position=*((float *)((BYTE *)tracker+120));
    float current=total>0.01f?position/total:0.0f;
    if(!(current>=0.0f&&current<=1.0f))current=0.0f;
    /* The road chunks replace the live road mesh, so the capture must cover
     * the whole track at every tier. The tier governs how much stays loaded,
     * not how much road exists. */
    const int steps=100;
    const float max_progress=1.0f;
    if(current>max_progress)current=max_progress;
    unsigned strips=0;
    BYTE *main_road=NULL;
    int main_cursor=0;
    for(void **item=begin;item<end;item++){
        BYTE *strip=(BYTE *)*item;
        if(!readable(strip,424))continue;
        int type=*((int *)(strip+212));
        if(type==0){
            /* Do not sweep the live road strip; its current window is the
             * near-camera surface that must stay intact. */
            main_road=strip;
            main_cursor=*((int *)(strip+56));
            strips++;
            continue;
        }
        if(type==6||type==10){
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
        race_culling_strip_tick(strip,1,0,current,node);
        BYTE *custom=*(BYTE **)(strip+256);
        if(race_culling_context_dirty&&custom&&readable(custom,180)){
            BOOL have_next=readable(custom+12,4);
            DWORD next=have_next?*(DWORD *)(custom+12):0;
            if(have_next)*(DWORD *)(custom+12)=0;
            race_culling_context_dirty(custom);
            if(have_next)*(DWORD *)(custom+12)=next;
        }
        strips++;
    }

    int master_total=0;
    BYTE *capture_custom=NULL;
    if(main_road&&race_culling_strip_ctor){
        BYTE *capture=(BYTE *)VirtualAlloc(NULL,424,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
        if(capture&&race_culling_strip_ctor(capture,0)){
            memcpy(capture+64,main_road+64,72);
            memcpy(capture+136,main_road+136,12);
            memcpy(capture+216,main_road+216,16);
            *((int *)(capture+56))=0;
            *((int *)(capture+48))=0;
            void *body=*(void **)(capture+264);
            if(body&&race_culling_set_collision)race_culling_set_collision(body,0);
            capture_custom=*(BYTE **)(capture+256);
            if(capture_custom&&readable(capture_custom,180)){
                const unsigned cap=RACE_CAPTURE_VERTEX_CAP;
                if(race_capture_vertex_capacity<cap){
                    if(race_capture_vertices&&race_culling_operator_delete)race_culling_operator_delete(race_capture_vertices);
                    race_capture_vertices=race_culling_operator_new?(BYTE *)race_culling_operator_new((size_t)cap*40):NULL;
                    race_capture_vertex_capacity=race_capture_vertices?cap:0;
                }
                BYTE *vbig=race_capture_vertices;
                if(vbig){
                    *(BYTE **)(capture_custom+156)=vbig;
                    *(BYTE **)(capture_custom+160)=vbig+(size_t)cap*40;
                    *(BYTE **)(capture_custom+164)=vbig+(size_t)cap*40;
                }
            }
            for(int step=0;step<=steps;step++)race_culling_strip_tick(capture,1,0,(float)step/(float)steps*max_progress,node);
            master_total=*((int *)(capture+56));
            race_track_block_total=master_total;
            if(master_total>0&&track_len>0.1f)race_culling_block_distance=track_len/(float)master_total;
            if(race_retention_tier>0){
                float release=(float)race_window_behind*race_culling_block_distance;
                if(release<120.0f)release=120.0f;
                race_culling_release_window=release;
                if(race_culling_widen_behind(base,(double)release)){
                    char release_line[160];snprintf(release_line,sizeof(release_line),"Retention release window: %.1f world units.",release);log_line(release_line);
                }
            }
            if(master_total>0&&(unsigned)master_total*9>race_capture_vertex_capacity){
                char detail[180];snprintf(detail,sizeof(detail),"Road capture truncated: need=%u cap=%u; the road mesh wrapped.",
                    (unsigned)master_total*9,race_capture_vertex_capacity);log_line(detail);
            }
            if(capture_custom&&readable(capture_custom,180))*((BYTE *)capture_custom+20)=0;
            for(int off=268;off<=300;off+=32){
                for(int i=0;i<8;i++){
                    void *visual=*(void **)(capture+off+i*4);
                    if(visual&&readable(visual,132))*((BYTE *)visual+20)=0;
                }
            }
            char detail[180];snprintf(detail,sizeof(detail),"Road capture: total_blocks=%d main_cursor=%d verts=%u cap=%u.",
                master_total,main_cursor,master_total>0?(unsigned)master_total*9:0,race_capture_vertex_capacity);log_line(detail);
        }
    }
    if(main_road&&master_total>0&&capture_custom){
        /* Cover the whole road, including the pre-start blocks. The old split
         * skipped [0, main_cursor*9], assuming the live strip covered it, so
         * retention only began at the race start line. Hide the live road mesh
         * once the chunks exist so the two surfaces do not overlap. */
        race_culling_road_chunks_split(base,main_road,capture_custom,0,master_total*9,master_total,node);
        race_culling_force_custom(main_road,0);
    }else{
        log_line("Track prewarm deferred: road data is not ready.");
        return;
    }
    race_culling_prewarm_done=manager;
    race_culling_prewarm_road=main_road;
    race_culling_prewarm_track_len=track_len;
    char line[280];snprintf(line,sizeof(line),"Track prewarm: manager=%p road=%p track_len=%.1f strips=%u progress=%.4f main_cursor=%d total=%d chunks=%u.",
        manager,main_road,track_len,strips,current,main_cursor,master_total,race_culling_road_chunk_count);log_line(line);
}

/* The constructor's own 64-slot pool is far too small for the photo-mode
 * prewarm. Relocate its IL to a copy whose three ldc.i4.s 64 sites use the
 * tier-sized pool, then point the MethodDef RVA at the copy. The original body
 * stays in place, expanded to 127 slots, as a fallback for any path that
 * already compiled it or if the copy cannot be installed safely.
 *
 * A method RVA must stay inside the mapped PE image, and the rewritten body is
 * 10760 bytes, so it fits no inter-section gap. The zero tail of .data looked
 * free, but the game's static objects and arenas reuse it; the JIT then read
 * an overwritten header and track load failed with BadImageFormatException
 * "Invalid method header format 1". Place the copy in .reloc instead: the
 * loader consumes the base relocation records before this runs, no runtime
 * code reads them again, and the section lies inside both SizeOfRawData and
 * VirtualSize for every PE reader. */
static BYTE *race_track_ctor_image_slot(BYTE *base){
    /* .reloc spans RVA 0x854000..0x885000. Stay clear of its first page so
     * the choice does not depend on the blob size. */
    static const DWORD rva=0x855000;
    BYTE *memory=base+rva;
    return readable(memory,RERIFF_TRACK_CTOR_BLOB_SIZE)?memory:NULL;
}
static BOOL race_track_pool_install(BYTE *base,int pool){
    static BOOL attempted,installed;
    if(attempted)return installed;
    attempted=TRUE;
    if(!readable(base+RERIFF_TRACK_CTOR_RVA_FIELD,4)){
        log_line("Track ctor relocation: MethodDef RVA is not readable.");
        return FALSE;
    }
    DWORD *slot=(DWORD *)(base+RERIFF_TRACK_CTOR_RVA_FIELD);
    if(*slot!=0x271e78){
        char line[160];snprintf(line,sizeof(line),"Track ctor relocation skipped: MethodDef RVA is %08X.",(unsigned)*slot);log_line(line);
        return FALSE;
    }
    BYTE *memory=race_track_ctor_image_slot(base);
    if(!memory){
        log_line("Track ctor relocation: .reloc image range is unavailable; keeping the 127-slot body.");
        return FALSE;
    }
    char range[128];snprintf(range,sizeof(range),"Track ctor .reloc range=%08X.",(unsigned)((BYTE *)memory-base));log_line(range);
    DWORD old,ignored;
    if(!VirtualProtect(memory,RERIFF_TRACK_CTOR_BLOB_SIZE,PAGE_READWRITE,&old)){
        log_line("Track ctor relocation: in-image body range is not writable.");
        return FALSE;
    }
    static BYTE body[RERIFF_TRACK_CTOR_BLOB_SIZE];
    memcpy(body,race_track_ctor_blob,sizeof(body));
    /* Give the type-2/3 wall custom mesh room for the whole driven edge. */
    for(unsigned i=0;i+5<=sizeof(body);i++){
        if(body[i]==0x20&&body[i+1]==0x58&&body[i+2]==0x06&&body[i+3]==0x00&&body[i+4]==0x00){
            *(int *)(body+i+1)=65536;break;
        }
    }
    if(pool!=512){
        int replaced=0;
        for(unsigned i=0;i+5<=sizeof(body);i++){
            if(body[i]==0x20&&body[i+1]==0x00&&body[i+2]==0x02&&body[i+3]==0x00&&body[i+4]==0x00){
                *(int *)(body+i+1)=pool;replaced++;break;
            }
        }
        if(replaced!=1)log_line("Track ctor pool patch: expected one 512 immediate; using the blob value.");
    }
    memcpy(memory,body,sizeof(body));
    VirtualProtect(memory,RERIFF_TRACK_CTOR_BLOB_SIZE,old,&ignored);
    /* The CLR reads this header at first JIT. Refuse to redirect the MethodDef
     * if the copy did not survive the write; the 127-slot original remains. */
    if(memcmp(memory,body,sizeof(body))||(memory[0]&3)!=3){
        log_line("Track ctor relocation: .reloc body did not verify; keeping the 127-slot body.");
        return FALSE;
    }
    DWORD rva=(DWORD)(memory-base);
    if(!VirtualProtect(slot,4,PAGE_READWRITE,&old)){
        log_line("Track ctor relocation: metadata page is not writable.");
        return FALSE;
    }
    *slot=rva;
    VirtualProtect(slot,4,old,&ignored);
    FlushInstructionCache(GetCurrentProcess(),memory,RERIFF_TRACK_CTOR_BLOB_SIZE);
    char readback[128];snprintf(readback,sizeof(readback),"Track ctor RVA readback=%08X.",(unsigned)*slot);log_line(readback);
    char line[192];snprintf(line,sizeof(line),"Track ctor relocated: RVA %08X -> %08X, large pool=%d, small pool=127, blob=%u bytes.",
        0x271e78u,(unsigned)rva,pool,(unsigned)RERIFF_TRACK_CTOR_BLOB_SIZE);log_line(line);
    installed=TRUE;
    race_track_pool_base=base;
    race_track_pool_relocated=TRUE;
    return TRUE;
}

/* Managed startup calls these to have the runtime parse the relocated header
 * before a race exists. If it rejects the copy, restore the original RVA and
 * leave the 127-slot in-place body as the fallback instead of crashing at song
 * load. */
__declspec(dllexport) int __cdecl ReRiffTrackPoolRelocated(void){
    return race_track_pool_relocated?1:0;
}
__declspec(dllexport) unsigned __cdecl ReRiffTrackPoolRva(void){
    BYTE *base=race_track_pool_base?race_track_pool_base:(BYTE *)GetModuleHandleW(NULL);
    if(!readable(base+RERIFF_TRACK_CTOR_RVA_FIELD,4))return 0;
    return *(unsigned *)(base+RERIFF_TRACK_CTOR_RVA_FIELD);
}
__declspec(dllexport) void __cdecl ReRiffTrackPoolValidated(void){
    if(race_track_pool_relocated)log_line("Track ctor relocation validated.");
}
__declspec(dllexport) int __cdecl ReRiffTrackPoolRestore(void){
    BYTE *base=race_track_pool_base?race_track_pool_base:(BYTE *)GetModuleHandleW(NULL);
    DWORD *slot=(DWORD *)(base+RERIFF_TRACK_CTOR_RVA_FIELD);
    DWORD old,ignored;
    if(!race_track_pool_relocated||!readable(slot,4))return 0;
    if(!VirtualProtect(slot,4,PAGE_READWRITE,&old))return 0;
    *slot=0x271e78;
    VirtualProtect(slot,4,old,&ignored);
    race_track_pool_relocated=FALSE;
    log_line("Track ctor relocation reverted to the 127-slot in-place body.");
    return 1;
}

/* gaTrackStrip.{ctor} creates three 64-entry pools: the elVisual3d vector at
 * +164, blockPoolFlags at +176, and the initialization loop bound. Raise the
 * three ldc.i4.s 64 sites to 127 before the first track load. The constructor
 * then allocates distinct visuals for the whole track instead of recycling
 * the 64-slot pool. */
static BOOL race_culling_expand_pool(BYTE *base){
    static const DWORD sites[]={0x2731c4,0x2731cd,0x273a7a};
    BYTE *addresses[3];
    for(int i=0;i<3;i++){
        addresses[i]=base+sites[i];
        if(!readable(addresses[i],2)||addresses[i][0]!=0x1f||addresses[i][1]!=0x40)return FALSE;
    }
    DWORD old,ignored;
    if(!VirtualProtect(addresses[0],sites[2]-sites[0]+2,PAGE_READWRITE,&old))return FALSE;
    for(int i=0;i<3;i++)addresses[i][1]=0x7f;
    VirtualProtect(addresses[0],sites[2]-sites[0]+2,old,&ignored);
    return TRUE;
}

/* tickBlocks retires the oldest block through the branch at IL_01e7. Turn
 * that beq into an unconditional br so blocks accumulate for photo mode;
 * the post-tick visual pass keeps their visuals visible. Applied before the
 * first race tick so the CLR has not compiled this method yet. */
static BOOL race_culling_retain_blocks(BYTE *base){
    /* tickBlocks retires blocks behind the current progress through this beq.
     * Replace the num2 load with ldc.i4.m1 + nop so the compare is always
     * -1 == -1 and the erase path is skipped. Keeping beq.s (instead of a raw
     * br.s) leaves the IL evaluation stack balanced. tickSpecialBlocks is left
     * vanilla so destructible special blocks (the barriers across the track)
     * still retire after they are hit. */
    BYTE *site=base+0x26c624;
    static const BYTE expected[]={0x11,0x08,0x15,0x2e,0x33};
    if(!readable(site,sizeof(expected))||memcmp(site,expected,sizeof(expected)))return FALSE;
    DWORD old,ignored;
    if(!VirtualProtect(site,sizeof(expected),PAGE_READWRITE,&old))return FALSE;
    site[0]=0x15;
    site[1]=0x00;
    VirtualProtect(site,sizeof(expected),old,&ignored);
    return TRUE;
}

/* Edge barriers are wall segments appended to the type-2/3 custom mesh.
 * spawnNewWallSegment erases the triangles behind the forward-only cursor, and
 * the ctor allocates only 1624 wall vertices, so the barrier vanishes just
 * behind the car. Enlarge the vertex pool and skip the erase: the wall then
 * accumulates over the driven track and stays visible in free look/photo. */
static BOOL race_culling_retain_walls(BYTE *base){
    BOOL ok=FALSE;
    BYTE *pool=base+0x27306c;
    static const BYTE pool_expected[]={0x20,0x58,0x06,0x00,0x00};
    if(readable(pool,sizeof(pool_expected))&&!memcmp(pool,pool_expected,sizeof(pool_expected))){
        DWORD old,ignored;
        if(VirtualProtect(pool,sizeof(pool_expected),PAGE_READWRITE,&old)){
            *(int *)(pool+1)=65536;
            VirtualProtect(pool,sizeof(pool_expected),old,&ignored);
            ok=TRUE;
        }
    }
    BYTE *erase=base+0x26e93d;
    static const BYTE erase_expected[]={0x11,0x04,0x2d,0x3e};
    if(readable(erase,sizeof(erase_expected))&&!memcmp(erase,erase_expected,sizeof(erase_expected))){
        DWORD old,ignored;
        if(VirtualProtect(erase,sizeof(erase_expected),PAGE_READWRITE,&old)){
            erase[0]=0x2b;erase[1]=0x40;erase[2]=0x00;erase[3]=0x00;
            VirtualProtect(erase,sizeof(erase_expected),old,&ignored);
            ok=TRUE;
        }
    }
    return ok;
}

/* Barricades and ramps use a hard-coded -30 behind window: the wall is hidden
 * and its pooled prop is released as soon as the player is 30 units past it.
 * A ramp throws the car forward, which pushes the ramp-side walls past that
 * window while they are still beside the car, so they vanish early and the
 * prop is recycled. Raise the inline -30.0 literal to the retained behind
 * window so those walls stay attached and visible. */
static BOOL race_culling_widen_behind(BYTE *base,double behind){
    static const DWORD sites[]={0x23afd7,0x23c940};
    BOOL ok=FALSE;
    for(int i=0;i<2;i++){
        BYTE *site=base+sites[i];
        if(!readable(site,sizeof(double)))continue;
        double current,value=-behind;
        memcpy(&current,site,sizeof(current));
        if(current==value){ok=TRUE;continue;}
        if(!(current<0.0))continue;
        DWORD old,ignored;
        if(!VirtualProtect(site,sizeof(value),PAGE_READWRITE,&old))continue;
        memcpy(site,&value,sizeof(value));
        VirtualProtect(site,sizeof(value),old,&ignored);
        ok=TRUE;
    }
    return ok;
}

static BOOL install_race_culling(BYTE *base){
    WCHAR value[16];
    WCHAR client[MAX_PATH];wcsncpy(client,config_path,MAX_PATH-1);client[MAX_PATH-1]=0;
    WCHAR *slash=wcsrchr(client,L'\\');if(slash)wcscpy(slash+1,L"client.ini");
    GetPrivateProfileStringW(L"graphics",L"disable_culling",L"false",value,16,client);
    BOOL disable_culling=!_wcsicmp(value,L"true")||!_wcsicmp(value,L"yes")||!wcscmp(value,L"1");
    int tier=GetPrivateProfileIntW(L"graphics",L"visual_retention",0,client);
    if(tier<0)tier=0;if(tier>10)tier=10;
    race_retention_tier=tier;
    BOOL visual_retention=tier>0;
    race_culling_enabled=disable_culling||visual_retention;
    reriff_two_sided=race_culling_enabled;
    GetPrivateProfileStringW(L"camera",L"race_orbit_trace",L"false",value,16,client);
    race_culling_trace=!_wcsicmp(value,L"true")||!_wcsicmp(value,L"yes")||!wcscmp(value,L"1");
    WCHAR buildings[16],occluders[16];
    GetPrivateProfileStringW(L"graphics",L"retain_buildings",L"auto",buildings,16,client);
    GetPrivateProfileStringW(L"graphics",L"hide_occluders",L"true",occluders,16,client);
    race_hide_occluders=!_wcsicmp(occluders,L"true")||!_wcsicmp(occluders,L"yes")||!wcscmp(occluders,L"1");
    GetPrivateProfileStringW(L"graphics",L"hide_foreign_road",L"true",occluders,16,client);
    race_hide_foreign_road=!_wcsicmp(occluders,L"true")||!_wcsicmp(occluders,L"yes")||!wcscmp(occluders,L"1");
    int render_width=GetPrivateProfileIntW(L"graphics",L"render_width",0,client);
    int render_height=GetPrivateProfileIntW(L"graphics",L"render_height",0,client);
    if(render_width>0&&render_height>0)race_screen_aspect=(float)render_width/(float)render_height;
    BOOL buildings_auto=!_wcsicmp(buildings,L"auto");
    race_retain_buildings=buildings_auto?visual_retention:(!_wcsicmp(buildings,L"true")||!_wcsicmp(buildings,L"yes")||!wcscmp(buildings,L"1"));
    if(!race_culling_enabled)return TRUE;
    if(!readable(base+0x278ea0,8)||!readable(base+0x27959c,8))return FALSE;
    race_culling_force_visible=(RaceCullingVisible)(base+0x278ea0);
    race_culling_on_visible=(RaceCullingVisible)(base+0x27959c);
    race_culling_context_dirty=(RaceCullingContextDirty)(base+0x53580);
    race_culling_set_collision=(RaceCullingSetCollision)(base+0x3bc80);
    if(readable(base+0x52d4b4,4))race_culling_operator_new=(RaceCullingOperatorNew)*(void **)(base+0x52d4b4);
    if(readable(base+0x52d4b0,4))race_culling_operator_delete=(RaceCullingOperatorDelete)*(void **)(base+0x52d4b0);
    BOOL expanded=race_culling_expand_pool(base);
    race_culling_pool_expanded=expanded;
    WCHAR pool_value[16];
    GetPrivateProfileStringW(L"graphics",L"track_pool_512",L"true",pool_value,16,client);
    BOOL use_pool=visual_retention||!_wcsicmp(pool_value,L"true")||!_wcsicmp(pool_value,L"yes")||!wcscmp(pool_value,L"1");
    int pool=visual_retention?128+((tier-1)*896)/9:512;
    race_retention_pool=pool;
    race_retention_block_cap=visual_retention?pool:0;
    race_window_behind=visual_retention?pool/2:0;
    race_window_ahead=visual_retention?pool-race_window_behind:0;
    BOOL behind=race_culling_widen_behind(base,race_window_behind>60?race_window_behind:120);
    BOOL relocated=use_pool?race_track_pool_install(base,pool):FALSE;
    BOOL retained=race_culling_retain_blocks(base);
    BOOL walls=race_culling_retain_walls(base);
    char detail[340];snprintf(detail,sizeof(detail),"Track visual retention tier=%d; trace=%d; block retention=%d; wall retention=%d; release window=%d; buildings=%s; occluders=%s; large pool=%d; window=%d behind + %d ahead.",
        tier,race_culling_trace?1:0,retained?1:0,walls?1:0,behind?1:0,race_retain_buildings?"retained":(buildings_auto?"vanilla(auto)":"vanilla"),race_hide_occluders?"on":"off",relocated?pool:0,race_window_behind,race_window_ahead);log_line(detail);
    return TRUE;
}

static BOOL race_culling_paused(BYTE *base){
    if(!readable(base+0x7d6668,4))return FALSE;
    void *race=*(void **)(base+0x7d6668);
    return readable(race,13)&&*((BYTE *)race+12)!=0;
}

static void race_culling_apply(void *manager,BOOL paused){
    race_culling_volume_count=race_culling_valid_count=race_culling_forced_count=0;
    if(!readable(manager,36))return;
    void **begin=*(void ***)((BYTE *)manager+28),**end=*(void ***)((BYTE *)manager+32);
    if(!begin||!end||end<begin||(BYTE *)end-(BYTE *)begin>32768)return;
    race_culling_volume_count=(unsigned)(end-begin);
    for(void **item=begin;item<end;item++){
        void *volume=*item;
        if(!readable(volume,316))continue;
        race_culling_valid_count++;
        /* All twelve viewport counters, not just the four the tick helper
         * samples, so split-screen and replay views stay eligible too. */
        for(int view=0;view<12;view++)*((WORD *)((BYTE *)volume+124+view*2))=1;
        if(!paused)continue;
        race_culling_forced_count++;
        for(int view=0;view<4;view++){
            if(race_culling_force_visible)race_culling_force_visible(volume,view,1);
            if(race_culling_on_visible)race_culling_on_visible(volume,view,1);
        }
    }
}

#define RACE_SNAPSHOT_MAX 1024
static void *race_prop_snapshot[RACE_SNAPSHOT_MAX],*race_prop_vtable[RACE_SNAPSHOT_MAX];
static unsigned race_prop_snapshot_count;
static void *race_node_snapshot[RACE_SNAPSHOT_MAX],*race_node_vtable[RACE_SNAPSHOT_MAX];
static unsigned race_node_snapshot_count;
static void *race_prop_manager;

/* The trigger manager stores the player's world transform in
 * ms_transPlayers; the same matrix used by trigger tests. Project a prop onto
 * the car's forward axis to decide whether it is still inside the tier's
 * behind window. */
static BOOL race_culling_player_pose(BYTE *base,float *pos,float *fwd){
    if(!readable(base+0x7a4998,48))return FALSE;
    const float *m=(const float *)(base+0x7a4998);
    pos[0]=m[9];pos[1]=m[10];pos[2]=m[11];
    fwd[0]=m[6];fwd[1]=m[7];fwd[2]=m[8];
    float length=fwd[0]*fwd[0]+fwd[1]*fwd[1]+fwd[2]*fwd[2];
    if(!(length>0.0001f))return FALSE;
    length=sqrtf(length);fwd[0]/=length;fwd[1]/=length;fwd[2]/=length;
    return TRUE;
}
static BOOL race_prop_along_ok(const float *pos){
    if(!race_prop_gate_active)return TRUE;
    float dx=pos[0]-race_prop_gate_pos[0],dy=pos[1]-race_prop_gate_pos[1],dz=pos[2]-race_prop_gate_pos[2];
    float along=dx*race_prop_gate_fwd[0]+dy*race_prop_gate_fwd[1]+dz*race_prop_gate_fwd[2];
    return along>=-race_prop_gate_behind&&along<=race_prop_gate_ahead;
}
/* Always reject dead props/nodes. When a tier window is active also reject
 * entries farther behind than the retained block window. */
static BOOL race_prop_keep(void *object,size_t dead_offset){
    if(!object||!readable(object,8))return FALSE;
    if(dead_offset&&readable((BYTE *)object+dead_offset,1)&&*((BYTE *)object+dead_offset)!=0)return FALSE;
    if(!race_prop_gate_active)return TRUE;
    if(dead_offset==493){
        BYTE *prop=(BYTE *)object;
        void *visual=readable(prop+288,4)?*(void **)(prop+288):NULL;
        if(!visual||!readable(visual,132))return TRUE;
        return race_prop_along_ok((float *)((BYTE *)visual+76));
    }
    if(dead_offset==121){
        BYTE *node=(BYTE *)object;
        void **begin=readable(node+40,4)?*(void ***)(node+40):NULL,**end=readable(node+44,4)?*(void ***)(node+44):NULL;
        if(!begin||!end||end<begin||(BYTE *)end-(BYTE *)begin>2000*4)return TRUE;
        for(void **item=begin;item<end;item++){
            BYTE *piece=(BYTE *)*item;
            if(!readable(piece,132))continue;
            void *visual=readable(piece+16,4)?*(void **)(piece+16):NULL;
            if(!visual||!readable(visual,132))continue;
            return race_prop_along_ok((float *)((BYTE *)visual+76));
        }
    }
    return TRUE;
}

/* gaPropManager.tick drops props/nodes from the active vectors once their own
 * tick/setup call says they are inactive. The object is still alive (usually
 * asleep), and the vector keeps its capacity, so re-append the snapshot entry
 * at the current end when it is missing. The vtable check rejects entries that
 * were destroyed and reused. */
static unsigned race_culling_readd(void **vector,size_t object_size,void **snapshot,void **vtable,unsigned *count,size_t dead_offset){
    if(!vector)return 0;
    void **begin=(void **)vector[0],**end=(void **)vector[1],**cap=(void **)vector[2];
    if(!begin||!end||!cap||end<begin||cap<end)return 0;
    if((size_t)((BYTE *)cap-(BYTE *)begin)>20000*4)return 0;
    unsigned readded=0;
    for(void **item=begin;item<end;item++){
        void *object=*item;
        if(!readable(object,object_size))continue;
        if(!race_prop_keep(object,dead_offset))continue;
        BOOL known=FALSE;
        for(unsigned i=0;i<*count;i++)if(snapshot[i]==object){known=TRUE;break;}
        if(!known&&*count<RACE_SNAPSHOT_MAX){
            snapshot[*count]=object;
            vtable[*count]=*(void **)object;
            (*count)++;
        }
    }
    if(dead_offset){
        unsigned kept=0;
        for(unsigned i=0;i<*count;i++){
            void *object=snapshot[i];
            if(!race_prop_keep(object,dead_offset))continue;
            snapshot[kept]=object;
            vtable[kept]=vtable[i];
            kept++;
        }
        *count=kept;
    }
    for(unsigned i=0;i<*count;i++){
        void *object=snapshot[i];
        BOOL present=FALSE;
        for(void **item=begin;item<end;item++)if(*item==object){present=TRUE;break;}
        if(present)continue;
        if(!readable(object,object_size)||*(void **)object!=vtable[i])continue;
        if(end+1>cap){
            size_t used=(size_t)((BYTE *)end-(BYTE *)begin)/4;
            size_t next=used+16;
            BYTE *fresh=race_culling_operator_new?(BYTE *)race_culling_operator_new(next*4):NULL;
            if(!fresh)continue;
            memcpy(fresh,begin,used*4);
            ((void **)fresh)[used]=object;
            vector[0]=fresh;
            vector[1]=fresh+(used+1)*4;
            vector[2]=fresh+next*4;
            begin=(void **)fresh;
            end=begin+used+1;
            cap=begin+next;
            readded++;
            continue;
        }
        *end=object;
        end++;
        vector[1]=end;
        readded++;
    }
    return readded;
}

static void race_culling_props(BYTE *base){
    static BOOL announced;
    race_culling_prop_count=race_culling_prop_forced=0;
    if(!race_culling_visual){
        if(!race_culling_visual_announced){race_culling_visual_announced=TRUE;log_line("Culling prop visibility bridge unavailable; trigger culling fallback only.");}
        return;
    }
    if(!readable(base+0x7e3080,4))return;
    void *manager=*(void **)(base+0x7e3080);
    if(!readable(manager,484))return;
    if(manager!=race_prop_manager){
        race_prop_manager=manager;
        race_prop_snapshot_count=race_node_snapshot_count=0;
    }
    float pose[3],forward[3];
    BOOL pose_ok=race_retention_tier>0&&race_culling_player_pose(base,pose,forward);
    float behind_world=(float)race_window_behind*race_culling_block_distance;
    float ahead_world=(float)race_window_ahead*race_culling_block_distance;
    if(ahead_world<600.0f)ahead_world=600.0f;
    if(pose_ok&&behind_world>0.0f){
        race_prop_gate_active=TRUE;race_prop_gate_behind=behind_world;race_prop_gate_ahead=ahead_world;
        memcpy(race_prop_gate_pos,pose,sizeof(pose));
        memcpy(race_prop_gate_fwd,forward,sizeof(forward));
    }else{
        race_prop_gate_active=FALSE;
    }
    unsigned prop_readd=race_culling_readd((void **)((BYTE *)manager+448),572,race_prop_snapshot,race_prop_vtable,&race_prop_snapshot_count,493);
    prop_readd+=race_culling_readd((void **)((BYTE *)manager+460),572,race_prop_snapshot,race_prop_vtable,&race_prop_snapshot_count,493);
    unsigned node_readd=race_culling_readd((void **)((BYTE *)manager+472),52,race_node_snapshot,race_node_vtable,&race_node_snapshot_count,121);
    if(race_culling_trace&&(race_culling_frames%120)==0){
        void **pb=*(void ***)((BYTE *)manager+460),**pe=*(void ***)((BYTE *)manager+464);
        unsigned active=(pb&&pe&&pe>=pb)?(unsigned)(pe-pb):0;
        char line[220];snprintf(line,sizeof(line),"Culling props: active=%u snapshots=%u/%u readd=%u/%u.",
            active,race_prop_snapshot_count,race_node_snapshot_count,prop_readd,node_readd);log_line(line);
    }
    /* gaPropManager keeps its ticking props in the vector at +460. The +448
     * vector is only the add/dedupe list and is normally empty, which made the
     * old code report props=0 and skip the road-edge prop visuals. Grouped
     * destructibles (breakable walls) are gaPropNodes in the +472 vector; each
     * node owns DamagePiece pointers at +40 and each piece's visual is +16. */
    void **begin=*(void ***)((BYTE *)manager+460),**end=*(void ***)((BYTE *)manager+464);
    if(begin&&end&&end>=begin&&(BYTE *)end-(BYTE *)begin<=20000*4){
        race_culling_prop_count=(unsigned)(end-begin);
        if(!announced){
            announced=TRUE;
            char line[160];snprintf(line,sizeof(line),"Culling props: manager=%p active=%u.",manager,race_culling_prop_count);log_line(line);
        }
        for(void **item=begin;item<end;item++){
            void *prop=*item;
            if(!readable(prop,572))continue;
            /* forceBreak sets +493 once the prop is broken and hides its
             * visual. Keep forcing only intact props so a smashed wall clears.
             * The tier gate also drops props that have fallen behind the
             * retained window instead of keeping them for the whole race. */
            if(!race_prop_keep(prop,493))continue;
            void *visual=*(void **)((BYTE *)prop+288);
            if(!readable(visual,132))continue;
            /* Do not touch gaPropBase+496/+464. Those drive the prop's own
             * setVisible bookkeeping; clearing them made destructible props
             * (barricades/fences) stop drawing. Only push the visual itself. */
            *((DWORD *)((BYTE *)visual+128))=0x0FFF;
            *((BYTE *)visual+137)&=(BYTE)~1; /* disable view-frustum culling */
            *((BYTE *)visual+20)=1;
            race_culling_visual(visual,1);
            race_culling_prop_forced++;
        }
    }
    void **nbegin=*(void ***)((BYTE *)manager+472),**nend=*(void ***)((BYTE *)manager+476);
    if(!nbegin||!nend||nend<nbegin||(BYTE *)nend-(BYTE *)nbegin>20000*4)return;
    for(void **item=nbegin;item<nend;item++){
        BYTE *node=(BYTE *)*item;
        if(!readable(node,122))continue;
        if(!race_prop_keep(node,121))continue; /* damaged/behind: let it clear */
        void **pbegin=*(void ***)(node+40),**pend=*(void ***)(node+44);
        if(!pbegin||!pend||pend<pbegin||(BYTE *)pend-(BYTE *)pbegin>2000*4)continue;
        for(void **piece_item=pbegin;piece_item<pend;piece_item++){
            BYTE *piece=(BYTE *)*piece_item;
            if(!readable(piece,132))continue;
            void *visual=*(void **)(piece+16);
            if(!readable(visual,132))continue;
            /* Leave the piece's own visible flag alone: a broken-off piece is
             * hidden by gaPropNodes and must stay hidden. Only widen its draw
             * mask and clear the frustum flag. */
            *((DWORD *)((BYTE *)visual+128))=0x0FFF;
            *((BYTE *)visual+137)&=(BYTE)~1;
            race_culling_prop_forced++;
        }
    }
    race_prop_gate_active=FALSE;
}

static float race_culling_player_distance(BYTE *base);
static void race_culling_ramps(BYTE *base){
    race_culling_ramp_count=race_culling_ramp_forced=0;
    if(!race_culling_visual)return;
    BOOL gate=race_retention_tier>0;
    float player=gate?race_culling_player_distance(base):0.0f;
    float behind_world=(float)race_window_behind*race_culling_block_distance;
    float ahead_world=(float)race_window_ahead*race_culling_block_distance;
    if(ahead_world<600.0f)ahead_world=600.0f;
    if(!readable(base+0x7db0cc,4))return;
    void *manager=*(void **)(base+0x7db0cc);
    if(!readable(manager,44))return;
    BYTE *begin=*(BYTE **)((BYTE *)manager+36),*end=*(BYTE **)((BYTE *)manager+40);
    if(!begin||!end||end<begin||(size_t)(end-begin)>10000*24)return;
    race_culling_ramp_count=(unsigned)((end-begin)/24);
    for(BYTE *ramp=begin;ramp<end;ramp+=24){
        if(gate&&readable(ramp+12,4)){
            float delta=*((float *)(ramp+12))-player;
            if(delta<-behind_world||delta>ahead_world)continue;
        }
        void *visual=*(void **)ramp;
        if(!readable(visual,132))continue;
        *((BYTE *)visual+20)=1;
        *((DWORD *)((BYTE *)visual+128))=0x0FFF;
        *((BYTE *)visual+137)&=(BYTE)~1; /* disable view-frustum culling */
        race_culling_visual(visual,1);
        race_culling_ramp_forced++;
    }
}

/* Bound the retained visual blocks to the tier's behind + ahead window. The
 * original erase is suppressed by the retention patch, so trim here and hide
 * the pool visuals that leave the window before compacting the block vector. */
static float race_culling_player_distance(BYTE *base){
    if(!readable(base+0x7d5930,4))return 0.0f;
    void *players=*(void **)(base+0x7d5930);
    if(!readable(players,52))return 0.0f;
    void *list=*(void **)((BYTE *)players+48);
    if(!readable(list,4))return 0.0f;
    void *local=*(void **)list;
    if(!readable(local,8))return 0.0f;
    void *tracker=*(void **)((BYTE *)local+4);
    if(!readable(tracker,124))return 0.0f;
    return *((float *)((BYTE *)tracker+120));
}
static void race_culling_hide_block(BYTE *blocks,BYTE *block,void **visuals){
    int index=*((int *)(block+80));
    if(index<0||!visuals)return;
    void **slot=(void **)((BYTE *)visuals+index*4);
    if(!readable(slot,4))return;
    void *visual=*slot;
    if(!visual||!readable(visual,132))return;
    *((BYTE *)visual+20)=0;
    *((DWORD *)((BYTE *)visual+128))=0;
    if(race_culling_visual)race_culling_visual(visual,0);
    (void)blocks;
}
static void race_culling_trim_strip(BYTE *strip){
    if(race_photo_active)return; /* photo mode keeps every spawned block */
    if(race_window_behind<=0&&race_window_ahead<=0)return;
    BYTE *blocks=*(BYTE **)(strip+152),*blocks_end=*(BYTE **)(strip+156);
    if(!blocks||!blocks_end||blocks_end<blocks||((size_t)(blocks_end-blocks)%88))return;
    size_t count=(size_t)(blocks_end-blocks)/88;
    if(!count)return;
    /* Block +76 stores the strip's spawn cursor value, and tick() advances that
     * cursor to the car's node index as it spawns. Use the cursor itself as the
     * window centre; the car's world distance is a different coordinate space
     * and sliding it against block steps pushed the window to the list end. */
    int cursor=*((int *)(strip+56)),cursor_b=*((int *)(strip+60));
    if(cursor_b>0&&cursor_b<cursor)cursor=cursor_b;
    float player_step=cursor>0?(float)cursor:0.0f;
    size_t player_index=0;
    while(player_index<count&&*((float *)(blocks+player_index*88+76))<player_step)player_index++;
    size_t keep_start=player_index>(size_t)race_window_behind?player_index-(size_t)race_window_behind:0;
    size_t keep_end=player_index+(size_t)race_window_ahead;
    if(keep_end>count)keep_end=count;
    if(keep_start==0&&keep_end==count)return;
    void **visuals=*(void ***)(strip+164);
    for(size_t i=0;i<keep_start;i++)race_culling_hide_block(blocks,blocks+i*88,visuals);
    for(size_t i=keep_end;i<count;i++)race_culling_hide_block(blocks,blocks+i*88,visuals);
    size_t keep=keep_end-keep_start;
    memmove(blocks,blocks+keep_start*88,keep*88);
    *(BYTE **)(strip+156)=blocks+keep*88;
}

/* ---- Ahead scrolling signs via side type-6 strips -----------------------
 * The original type-6 strip owns exactly 8 base + 8 glow sign visuals and
 * tickScoreZone places them at the pace-marker time and three score-zone
 * steps behind it. Instead of converting +268/+300 to vectors (which would
 * also require destructor and EH changes), allocate independent type-6
 * strips, share the live strip's spline control blocks and tick each one at
 * a shifted pace time. Their own custom mesh and score-zone text are hidden;
 * only the sign visuals remain. */
static BOOL race_culling_player_state(BYTE *base,float *distance,float *progress,void **tracker_out){
    if(!readable(base+0x7d5930,4))return FALSE;
    void *players=*(void **)(base+0x7d5930);
    if(!readable(players,52))return FALSE;
    void *list=*(void **)((BYTE *)players+48);
    if(!readable(list,4))return FALSE;
    void *local=*(void **)list;
    if(!readable(local,8))return FALSE;
    void *tracker=*(void **)((BYTE *)local+4);
    if(!readable(tracker,124))return FALSE;
    float total=*((float *)((BYTE *)tracker+116)),position=*((float *)((BYTE *)tracker+120));
    if(distance)*distance=position;
    if(progress)*progress=total>0.01f?position/total:0.0f;
    if(tracker_out)*tracker_out=tracker;
    return TRUE;
}
static void *race_culling_camera_player(BYTE *base){
    if(!readable(base+0x7cb408,4))return NULL;
    void *manager=*(void **)(base+0x7cb408);
    if(!readable(manager,4))return NULL;
    void *set=((void **)manager)[0];
    if(!readable(set,8))return NULL;
    void *player=*(void **)((BYTE *)set+4);
    return readable(player,76)?player:NULL;
}
/* gaPaceMarker.get() is ((uint*)gaRaceManager)[1]; the race manager pointer
 * is the same global the pause check already reads. */
static void *race_culling_pace(BYTE *base){
    if(!readable(base+0x7d6668,4))return NULL;
    BYTE *race=*(BYTE **)(base+0x7d6668);
    if(!readable(race,8))return NULL;
    void *pace=*(void **)(race+4);
    return readable(pace,12)?pace:NULL;
}
static BOOL race_culling_trackgen(BYTE *base,float *song_len,float *track_len,float *zone){
    if(!readable(base+0x7dc750,4))return FALSE;
    BYTE *gen=*(BYTE **)(base+0x7dc750);
    if(!gen||!readable(gen,288))return FALSE;
    float song=*((float *)(gen+160)),length=*((float *)(gen+280)),step=*((float *)(gen+284));
    if(song_len)*song_len=song;
    if(track_len)*track_len=length;
    if(zone)*zone=step;
    return song>0.001f&&length>0.001f;
}
static BYTE *race_culling_sign_main(BYTE *base,void **manager_out){
    if(!readable(base+0x7dce7c,4))return NULL;
    void *manager=*(void **)(base+0x7dce7c);
    if(!readable(manager,2728))return NULL;
    void **begin=*(void ***)((BYTE *)manager+2720),**end=*(void ***)((BYTE *)manager+2724);
    if(!begin||!end||end<begin||(size_t)((BYTE *)end-(BYTE *)begin)>256*sizeof(void *))return NULL;
    if(manager_out)*manager_out=manager;
    for(void **item=begin;item<end;item++){
        BYTE *strip=(BYTE *)*item;
        if(!readable(strip,424))continue;
        if(*((int *)(strip+212))==6)return strip;
    }
    return NULL;
}
static void race_culling_sign_hide_extras(BYTE *strip){
    if(!readable(strip,424))return;
    BYTE *custom=*(BYTE **)(strip+256);
    if(custom&&readable(custom,132)){
        *((BYTE *)custom+20)=0;
        *((DWORD *)((BYTE *)custom+128))=0;
        if(race_culling_visual)race_culling_visual(custom,0);
    }
    for(int i=0;i<8;i++){
        void *two=*(void **)(strip+332+i*4);
        if(two&&readable(two,132)){
            /* elVisual2d shares elVisual's visible byte at +20. Do not touch
             * +128 here; that mask belongs to the 3D visual layout. */
            *((BYTE *)two+20)=0;
            if(race_culling_visual)race_culling_visual(two,0);
        }
    }
}
static void race_culling_sign_hide(BYTE *strip){
    race_culling_sign_hide_extras(strip);
    if(!readable(strip,424))return;
    for(int off=268;off<=300;off+=32){
        for(int i=0;i<8;i++){
            void *sign=*(void **)(strip+off+i*4);
            if(!sign||!readable(sign,132))continue;
            *((BYTE *)sign+20)=0;
            *((DWORD *)((BYTE *)sign+128))=0;
            if(race_culling_visual)race_culling_visual(sign,0);
        }
    }
}
/* tickScoreZone always writes the base sign transform but only toggles the
 * glow's visibility, so re-enable each placed base sign after the side tick.
 * A zero translation means the slot has never been placed (the ctor leaves
 * the matrix at identity); leave that one hidden. */
static void race_culling_sign_present(BYTE *strip){
    for(int i=0;i<8;i++){
        void *base=*(void **)(strip+268+i*4);
        if(base&&readable(base,132)){
            float *translation=(float *)((BYTE *)base+76);
            if(translation[0]!=0.0f||translation[1]!=0.0f||translation[2]!=0.0f){
                *((BYTE *)base+20)=1;
                if(race_culling_visual)race_culling_visual(base,1);
            }
            *((DWORD *)((BYTE *)base+128))=0x0FFF;
            *((BYTE *)base+137)&=(BYTE)~1;
        }
        void *glow=*(void **)(strip+300+i*4);
        if(glow&&readable(glow,132)){
            *((DWORD *)((BYTE *)glow+128))=0x0FFF;
            *((BYTE *)glow+137)&=(BYTE)~1;
        }
    }
}
static void race_culling_sign_link(BYTE *strip,BYTE *main){
    if(!readable(strip,424)||!readable(main,232))return;
    /* Reuse the live type-6 spline and score-zone state. The side strip is
     * never destroyed, so sharing these control blocks is safe. */
    memcpy(strip+64,main+64,72);
    memcpy(strip+136,main+136,12);
    memcpy(strip+216,main+216,16);
    /* Type 6 has no spawn case, so nothing is created by tick. Mark both
     * side counters as already complete to skip the empty spawn loop. */
    *((int *)(strip+56))=-1;
    *((int *)(strip+60))=-1;
}
static BYTE *race_culling_sign_create(BYTE *main){
    if(!race_culling_strip_ctor)return NULL;
    BYTE *strip=(BYTE *)VirtualAlloc(NULL,424,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!strip)return NULL;
    if(!race_culling_strip_ctor(strip,6)){
        VirtualFree(strip,0,MEM_RELEASE);
        return NULL;
    }
    race_culling_sign_link(strip,main);
    race_culling_sign_hide(strip);
    return strip;
}
static void race_culling_sign_tick(BYTE *base){
    (void)base;
    return; /* scrolling rails and score zones stay vanilla for now */
    if(race_retention_tier<=0||!race_culling_strip_tick||!race_culling_strip_ctor)return;
    void *manager=NULL;
    BYTE *main=race_culling_sign_main(base,&manager);
    if(!main||!manager){
        for(int i=0;i<race_sign_strip_count;i++)race_culling_sign_hide((BYTE *)race_sign_strips[i]);
        race_sign_manager=NULL;
        return;
    }
    /* The live type-6 strip owns the rails/bases around the car. Its own tick
     * only toggles glow visibility, and the base signs stay hidden once the
     * distance rule trips; re-present them like the side strips. */
    race_culling_sign_present(main);
    if(race_sign_manager!=manager){
        for(int i=0;i<race_sign_strip_count;i++)race_culling_sign_hide((BYTE *)race_sign_strips[i]);
        race_sign_manager=manager;
        for(int i=0;i<race_sign_strip_count;i++)race_culling_sign_link((BYTE *)race_sign_strips[i],main);
        race_sign_announced=FALSE;
    }
    float distance=0.0f,progress=0.0f,song_len=0.0f,track_len=0.0f,zone=6.0f;
    void *tracker=NULL;
    if(!race_culling_player_state(base,&distance,&progress,&tracker))return;
    if(!race_culling_trackgen(base,&song_len,&track_len,&zone))return;

    int want=1;
    {
        int ahead=race_window_ahead>0?race_window_ahead:64;
        want=(ahead+63)/64;
        if(want<1)want=1;
        if(want>4)want=4;
    }
    while(race_sign_strip_count<want){
        BYTE *strip=race_culling_sign_create(main);
        if(!strip)break;
        race_sign_strips[race_sign_strip_count++]=strip;
    }
    if(!race_sign_strip_count)return;

    /* Block distance lets the tier's ahead block window become world units.
     * The prewarm records the measured block total for this manager. */
    float block_distance=1.8f;
    if(race_track_block_total>0&&track_len>0.001f)block_distance=track_len/(float)race_track_block_total;
    if(block_distance<0.25f)block_distance=0.25f;
    int strips=race_sign_strip_count;
    if(strips>4)strips=4;
    /* One strip covers the tier-1 ahead window (64 blocks). Higher tiers add
     * more strips at the same sign density instead of stretching one strip. */
    float step_distance=64.0f*block_distance;
    if(step_distance<12.0f)step_distance=12.0f;
    float window=step_distance*(float)strips;
    float spacing=step_distance/6.0f;
    /* Camera-relative in photo mode: centre the ahead window on the camera's
     * projected along-track offset instead of pinning it to the car. */
    float offset=0.0f;
    if(race_photo_active){
        void *player=race_culling_camera_player(base);
        float position[3],forward[3];
        if(player&&race_camera_player(player,position,forward)){
            offset=(race_photo_position[0]-position[0])*forward[0]
                  +(race_photo_position[1]-position[1])*forward[1]
                  +(race_photo_position[2]-position[2])*forward[2];
        }
        offset-=window*0.5f;
    }
    void *node=race_culling_back_node?race_culling_back_node(tracker,NULL,NULL):NULL;
    if(!node)return;
    void *pace=race_culling_pace(base);
    float *pace_time=(pace&&readable(pace,12))?(float *)((BYTE *)pace+8):NULL;
    float *zone_slot=NULL;
    if(readable(base+0x7dc750,4)){
        BYTE *gen=*(BYTE **)(base+0x7dc750);
        if(gen&&readable(gen,288))zone_slot=(float *)(gen+284);
    }
    /* tickScoreZone reads the global score-zone step for both its hidden mesh
     * and the sign pairs. Temporarily widening it spreads four pairs across
     * the strip's slice of the ahead window; restoring it keeps the live
     * strip's own layout untouched. */
    float saved_zone=zone;
    for(int i=0;i<strips;i++){
        BYTE *strip=(BYTE *)race_sign_strips[i];
        BYTE *custom=*(BYTE **)(strip+256);
        if(!custom||!readable(custom,180)||!*(void **)(strip+268)||!readable(*(void **)(strip+268),132))continue;
        race_culling_sign_link(strip,main);
        float anchor=offset+(float)(i+1)*step_distance;
        float delta=pace_time?anchor*(song_len/track_len):0.0f;
        float saved_time=pace_time?*pace_time:0.0f;
        if(zone_slot)*zone_slot=spacing;
        if(pace_time)*pace_time=saved_time+delta;
        race_culling_strip_tick(strip,1,0,progress,node);
        if(pace_time)*pace_time=saved_time;
        if(zone_slot)*zone_slot=saved_zone;
        race_culling_sign_hide_extras(strip);
        race_culling_sign_present(strip);
    }
    if(!race_sign_announced){
        race_sign_announced=TRUE;
        char detail[240];
        snprintf(detail,sizeof(detail),"Sign side strips: tier=%d count=%d window=%.1f step=%.1f spacing=%.1f zone=%.1f block=%.2f photo_offset=%.1f.",
            race_retention_tier,strips,window,step_distance,spacing,saved_zone,block_distance,offset);
        log_line(detail);
    }
    if(race_culling_trace&&(race_culling_frames%120)==0){
        void *visual=*(void **)((BYTE *)race_sign_strips[0]+268);
        float *matrix=(visual&&readable(visual,132))?(float *)((BYTE *)visual+76):NULL;
        int live_placed=0,live_visible=0;
        if(readable(main,424)){
            for(int i=0;i<8;i++){
                void *base=*(void **)(main+268+i*4);
                if(!base||!readable(base,132))continue;
                float *translation=(float *)((BYTE *)base+76);
                if(translation[0]!=0.0f||translation[1]!=0.0f||translation[2]!=0.0f)live_placed++;
                if(*((BYTE *)base+20)==1)live_visible++;
            }
        }
        char trace[340];
        snprintf(trace,sizeof(trace),"Sign trace: strips=%d window=%.1f step=%.1f spacing=%.1f distance=%.1f pace=%.2f photo=%d live=%d/%d sign=%.1f,%.1f,%.1f.",
            strips,window,step_distance,spacing,distance,pace_time?*pace_time:-1.0f,race_photo_active?1:0,
            live_visible,live_placed,
            matrix?matrix[0]:0.0f,matrix?matrix[1]:0.0f,matrix?matrix[2]:0.0f);
        log_line(trace);
    }
}

/* gaSegmentManager::Segment is logical track data: two node indices, a type,
 * spline values and a name. The rendered track blocks live on gaTrackStrip.
 * tickBlocks resolves each block's elVisual through strip+164; force those
 * visuals after the original tick so distance-based hiding cannot remove the
 * road surface. The strip vector is trackManager+2720 (clearTrackPhys). */
/* Types 11/12 are arch/gate strips with blocks around the whole span. Their
 * individual visual origins sit beside or above the road, so hiding only the
 * blocks that pass the lateral test leaves the rest of the arch on screen.
 * Treat the strip as one structure when its local progress reaches the car. */
static __attribute__((unused)) BOOL race_structure_strip_near(BYTE *strip,BYTE *blocks,BYTE *end){
    if(!strip||!blocks||!end||end<=blocks)return FALSE;
    int cursor=*((int *)(strip+56)),cursor_b=*((int *)(strip+60));
    if(cursor_b>0&&cursor_b<cursor)cursor=cursor_b;
    float first=*((float *)(blocks+76)),last=*((float *)((end-88)+76));
    return cursor>=first-20.0f&&cursor<=last+20.0f;
}
static void race_culling_strips(BYTE *base){
    static BYTE seen[10000];
    race_culling_strip_count=race_culling_strip_block_count=race_culling_strip_forced=0;
    race_culling_block_unique=race_culling_block_duplicate=0;
    race_building_strips=race_building_blocks=race_building_visible=0;
    race_culling_block_min=race_culling_block_max=0;
    memset(seen,0,sizeof(seen));
    if(!race_culling_visual||!readable(base+0x7dce7c,4))return;
    void *manager=*(void **)(base+0x7dce7c);
    if(!readable(manager,2732))return;
    void **begin=*(void ***)((BYTE *)manager+2720),**end=*(void ***)((BYTE *)manager+2724);
    if(!begin||!end||end<begin||(size_t)((BYTE *)end-(BYTE *)begin)>256*sizeof(void *))return;
    race_culling_strip_count=(unsigned)(end-begin);
    race_player_distance=race_culling_player_distance(base);
    /* Photo mode can move the camera far from the car while the race position
     * stays frozen. Advance the prop strips to the camera's along-track
     * position so scenery (road-edge rails, turbines, blocks) spawns where the
     * camera is looking instead of only near the car. Incremental ticks keep
     * model resources loading naturally, unlike a synthetic full-track sweep. */
    float photo_progress=-1.0f;
    void *photo_node=NULL;
    if(race_photo_active&&race_culling_strip_tick&&race_culling_back_node){
        float distance=0.0f,progress=0.0f,song_len=0.0f,track_len=0.0f,zone=6.0f;
        void *tracker=NULL;
        if(race_culling_player_state(base,&distance,&progress,&tracker)
            &&race_culling_trackgen(base,&song_len,&track_len,&zone)&&track_len>1.0f){
            void *player=race_culling_camera_player(base);
            float position[3],forward[3];
            if(player&&race_camera_player(player,position,forward)){
                float offset=(race_photo_position[0]-position[0])*forward[0]
                            +(race_photo_position[1]-position[1])*forward[1]
                            +(race_photo_position[2]-position[2])*forward[2];
                photo_progress=progress+offset/track_len;
                if(photo_progress<0.0f)photo_progress=0.0f;
                if(photo_progress>1.0f)photo_progress=1.0f;
                photo_node=race_culling_back_node(tracker,NULL,NULL);
                if(!photo_node)photo_progress=-1.0f;
            }
        }
    }
    for(void **item=begin;item<end;item++){
        BYTE *strip=(BYTE *)*item;
        if(!readable(strip,424))continue;
        int type=*((int *)(strip+212));
        if(type==13){
            /* Census the building strip before deciding whether to retain it,
             * so the trace can compare vanilla and retained draws. Each block
             * maps to one visual, so visible blocks are visible draw calls. */
            race_building_strips++;
            BYTE *bb=*(BYTE **)(strip+152),*be=*(BYTE **)(strip+156);
            void **vis=*(void ***)(strip+164);
            if(bb&&be&&be>bb&&(size_t)(be-bb)<=10000*88&&((size_t)(be-bb)%88)==0
                &&vis&&readable(vis,4)&&readable(bb,(size_t)(be-bb))){
                for(BYTE *block=bb;block<be;block+=88){
                    int index=*((int *)(block+80));
                    if(index<0||index>=10000)continue;
                    race_building_blocks++;
                    void *visual=*((void **)((BYTE *)vis+index*4));
                    if(visual&&readable(visual,132)&&*((BYTE *)visual+20)==1)race_building_visible++;
                }
            }
        }
        /* Leave destructible special blocks (type 10) vanilla so a wall that
         * has been hit retires instead of being forced back on screen. Distant
         * buildings (type 13) are also vanilla by default: the base game hides
         * a building two units behind the car, and forcing the retained window
         * would keep every building under and behind the track on the draw
         * list. [graphics] retain_buildings keeps the old behaviour for A/B. */
        if(type==10||(type==13&&!race_retain_buildings)){
            if(type==13)race_culling_building_occluders(base,strip);
            continue;
        }
        if(photo_progress>=0.0f&&photo_node&&type!=0&&type!=6
            &&race_culling_strip_tick)race_culling_strip_tick(strip,1,0,photo_progress,photo_node);
        race_culling_trim_strip(strip);
        /* The custom road/wall/zone mesh is one elVisualCustom at strip+256.
         * When the road is split into chunks the original type-0 mesh is
         * hidden; everything else is forced visible and its fade window is
         * widened for the backed-out camera. */
        if(type!=0&&type!=6)race_culling_force_custom(strip,1);
        if(race_culling_trace&&(race_culling_frames%120)==0){
            void **pool_begin=*(void ***)(strip+164),**pool_end=*(void ***)(strip+168);
            unsigned pool=pool_begin&&pool_end&&pool_end>=pool_begin?(unsigned)(pool_end-pool_begin):0;
            unsigned mesh_v=0,mesh_t=0;BYTE mesh_visible=0;
            BYTE *custom=*(BYTE **)(strip+256);
            if(custom&&readable(custom,180)){
                BYTE *vb=*(BYTE **)(custom+156),*ve=*(BYTE **)(custom+160);
                BYTE *tb=*(BYTE **)(custom+168),*te=*(BYTE **)(custom+172);
                if(vb&&ve&&ve>=vb)mesh_v=(unsigned)((ve-vb)/40);
                if(tb&&te&&te>=tb)mesh_t=(unsigned)((te-tb)/12);
                mesh_visible=*((BYTE *)custom+20);
            }
            char detail[200];snprintf(detail,sizeof(detail),"Culling strip type=%d pool=%u mesh_v=%u mesh_t=%u mesh_visible=%u cursor=%d.",*((int *)(strip+212)),pool,mesh_v,mesh_t,mesh_visible,*((int *)(strip+56)));log_line(detail);
        }
        BYTE *blocks=*(BYTE **)(strip+152),*blocks_end=*(BYTE **)(strip+156);
        if(!blocks||!blocks_end||blocks_end<blocks||(size_t)(blocks_end-blocks)>10000*88
            ||((size_t)(blocks_end-blocks)%88)||!readable(blocks,(size_t)(blocks_end-blocks)))continue;
        void **visuals=*(void ***)(strip+164);
        if(!visuals||!readable(visuals,4))continue;
        unsigned strip_blocks=0,strip_unique=0;BYTE strip_seen[256]={0};
        for(BYTE *block=blocks;block<blocks_end;block+=88){
            int index=*((int *)(block+80));
            if(index<0||index>=10000)continue;
            strip_blocks++;
            if(index<256&&!strip_seen[index]){strip_seen[index]=1;strip_unique++;}
            float progress=*((float *)(block+76));
            if(race_culling_strip_block_count==0||progress<race_culling_block_min)race_culling_block_min=progress;
            if(race_culling_strip_block_count==0||progress>race_culling_block_max)race_culling_block_max=progress;
            if(seen[index])race_culling_block_duplicate++;
            else{seen[index]=1;race_culling_block_unique++;}
            void **slot=(void **)((BYTE *)visuals+index*4);
            if(!readable(slot,4))continue;
            void *visual=*slot;
            if(!readable(visual,132))continue;
            race_culling_strip_block_count++;
            float *visual_pos=(float *)((BYTE *)visual+76);
            BOOL building_visual=type==8||type==9||type==13;
            BOOL structure_visual=type==11||type==12;
            BOOL hide=FALSE;
            if(building_visual||structure_visual){
                float pad=*((BYTE *)visual+20)==0?1.5f:0.0f;
                hide=race_occluder_visual_hit(base,visual,pad);
            }else if(race_occluder_foreign(strip,progress)){
                float pad=*((BYTE *)visual+20)==0?3.0f:0.0f;
                hide=race_occluder_track_hit(visual_pos,2.0f,pad,40.0f);
            }
            BOOL held=race_occluder_held(visual,race_culling_frames);
            if(hide)race_occluder_hold(visual,race_culling_frames);
            if(hide||held){
                race_culling_hide_visual(visual,building_visual||structure_visual);
                continue;
            }
            if(race_culling_trace&&(race_culling_frames%120)==0&&race_occluder_diag_count<5&&*((BYTE *)visual+20)==1
                &&(race_occluder_track_hit(visual_pos,30.0f,0.0f,200.0f)||race_occluder_screen_hit(visual_pos,0.2f))){
                char candidate[220];
                snprintf(candidate,sizeof(candidate),"Occluder candidate type=%d pos=(%.1f,%.1f,%.1f) progress=%.1f.",
                    type,visual_pos[0],visual_pos[1],visual_pos[2],progress);
                log_line(candidate);
                race_occluder_diag_count++;
            }
            if(*((BYTE *)visual+20)==1){
                *((DWORD *)((BYTE *)visual+128))=0x0FFF;
                *((BYTE *)visual+137)&=(BYTE)~1;
                continue;
            }
            *((DWORD *)((BYTE *)visual+128))=0x0FFF;
            *((BYTE *)visual+137)&=(BYTE)~1;
            *((BYTE *)visual+20)=1;
            race_culling_visual(visual,1);
            race_culling_strip_forced++;
        }
        if(race_culling_trace&&(race_culling_frames%120)==0){
            void **pool_begin=*(void ***)(strip+164),**pool_end=*(void ***)(strip+168);
            unsigned pool=pool_begin&&pool_end&&pool_end>=pool_begin?(unsigned)(pool_end-pool_begin):0;
            int cursor=*((int *)(strip+56)),cursor_b=*((int *)(strip+60));
            if(cursor_b>0&&cursor_b<cursor)cursor=cursor_b;
            float player_step=cursor>0?(float)cursor:0.0f;
            float first=blocks_end>blocks?*((float *)(blocks+76)):0.0f;
            float last=blocks_end>blocks?*((float *)(blocks_end-88+76)):0.0f;
            char detail[220];snprintf(detail,sizeof(detail),"Culling strip type=%d blocks=%u unique=%u current=%d pool=%u step=%.1f span=%.1f..%.1f.",
                *((int *)(strip+212)),strip_blocks,strip_unique,*((int *)(strip+188)),pool,player_step,first,last);log_line(detail);
        }
    }
    if(race_culling_trace&&(race_culling_frames%120)==0&&race_building_strips){
        char line[180];snprintf(line,sizeof(line),"Buildings: mode=%s strips=%u blocks=%u visible=%u.",
            race_retain_buildings?"retained":"vanilla",race_building_strips,race_building_blocks,race_building_visible);
        log_line(line);
    }
}

static void race_culling_counts(BYTE *base){
    race_culling_cuboid_count=race_culling_segment_count=0;
    if(readable(base+0x7dce7c,4)){
        void *track=*(void **)(base+0x7dce7c);
        if(readable(track,2428)){
            BYTE *begin=*(BYTE **)((BYTE *)track+2420),*end=*(BYTE **)((BYTE *)track+2424);
            if(begin&&end>=begin&&(size_t)(end-begin)<=10000*144)race_culling_cuboid_count=(unsigned)((end-begin)/144);
        }
    }
    if(readable(base+0x7e237c,4)){
        void *segments=*(void **)(base+0x7e237c);
        if(readable(segments,28)){
            BYTE *begin=*(BYTE **)((BYTE *)segments+20),*end=*(BYTE **)((BYTE *)segments+24);
            if(begin&&end>=begin&&(size_t)(end-begin)<=10000*80)race_culling_segment_count=(unsigned)((end-begin)/80);
        }
    }
}

static void race_culling_frame(void){
    readable_cache_reset();
    if(!race_culling_enabled)return;
    race_culling_frames++;
    BYTE *base=(BYTE *)GetModuleHandleW(NULL);
    race_culling_prewarm(base);
    void *manager=readable(base+0x7df324,4)?*(void **)(base+0x7df324):NULL;
    BOOL paused=race_culling_paused(base);
    race_occluder_buildings=race_occluder_blocks=race_occluder_chunks=0;
    race_occluder_diag_count=0;
    race_occluder_pose_valid=FALSE;race_occluder_block=-1;
    if(race_hide_occluders){
        race_occluder_pose_valid=race_culling_player_pose(base,race_occluder_pos,race_occluder_fwd);
        if(race_occluder_pose_valid){
            float distance=race_culling_player_distance(base);
            int estimate=race_culling_block_distance>0.01f?(int)(distance/race_culling_block_distance+0.5f):-1;
            race_occluder_block=race_occluder_locate_block(estimate);
        }
    }
    race_occluder_build_track();
    race_occluder_build_camera(base);
    race_occluder_prune(race_culling_frames);
    race_culling_apply(manager,paused);
    race_culling_strips(base);
    race_culling_sign_tick(base);
    race_culling_road_chunks_apply();
    race_culling_props(base);race_culling_ramps(base);
    if(!race_culling_trace)return;
    if(!race_culling_trace_announced){
        race_culling_trace_announced=TRUE;
        log_line("Culling trace enabled.");
    }
    race_culling_counts(base);
    if((race_culling_frames%120)!=0)return;
    char line[560];
    snprintf(line,sizeof(line),"Culling trace frame %u manager=%p volumes=%u valid=%u forced=%u props=%u prop_forced=%u ramps=%u ramp_forced=%u strips=%u blocks=%u block_forced=%u block_span=%.3f..%.3f block_unique=%u block_dup=%u cuboids=%u segments=%u paused=%d occluders=%u/%u/%u track_points=%u occluder_block=%d screen_camera=%d",race_culling_frames,manager,race_culling_volume_count,race_culling_valid_count,race_culling_forced_count,race_culling_prop_count,race_culling_prop_forced,race_culling_ramp_count,race_culling_ramp_forced,race_culling_strip_count,race_culling_strip_block_count,race_culling_strip_forced,race_culling_block_min,race_culling_block_max,race_culling_block_unique,race_culling_block_duplicate,race_culling_cuboid_count,race_culling_segment_count,paused?1:0,race_occluder_buildings,race_occluder_blocks,race_occluder_chunks,race_occluder_track_count,race_occluder_block,race_occluder_camera_valid?1:0);
    log_line(line);
    if(race_occluder_track_count){
        char xyz[220];
        snprintf(xyz,sizeof(xyz),"Occluder xyz: player=(%.1f,%.1f,%.1f) road_first=(%.1f,%.1f,%.1f) road_last=(%.1f,%.1f,%.1f).",
            race_occluder_pos[0],race_occluder_pos[1],race_occluder_pos[2],
            race_occluder_track[0][0],race_occluder_track[0][1],race_occluder_track[0][2],
            race_occluder_track[race_occluder_track_count-1][0],race_occluder_track[race_occluder_track_count-1][1],race_occluder_track[race_occluder_track_count-1][2]);
        log_line(xyz);
    }
}
