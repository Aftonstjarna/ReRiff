/* Verifies that retained props stop being forced once they are broken and
 * that the barricade/ramp release window is widened to the retained behind
 * window. gaPropBase.forceBreak sets byte +493 and hides the prop visual, so
 * forcing that prop visible kept smashed walls on screen; the barricade tick
 * releases its pooled prop at -30, which culled the walls beside ramps. */
#include "engine_menu.c"
#define CHECK(c) do{if(!(c)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c);return 1;}}while(0)
static unsigned visual_calls;
static void __cdecl force_visual(void *visual,BYTE visible){(void)visual;if(visible)visual_calls++;}
int main(void){
    enum{PROPS=2};
    BYTE *base=VirtualAlloc(NULL,0x900000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    BYTE *manager=VirtualAlloc(NULL,484,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    CHECK(base&&manager);
    BYTE *prop[PROPS],*visual[PROPS];
    void *prop_vector[PROPS];
    for(int i=0;i<PROPS;i++){
        prop[i]=VirtualAlloc(NULL,572,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
        visual[i]=VirtualAlloc(NULL,132,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
        CHECK(prop[i]&&visual[i]);
        *((void **)prop[i])=(void *)(size_t)(0x1000+i*256);
        *((void **)(prop[i]+288))=visual[i];
        prop_vector[i]=prop[i];
    }
    /* Prop 0 is intact, prop 1 has been broken. */
    *((BYTE *)prop[1]+493)=1;
    *((void ***)(manager+448))=NULL;
    *((void ***)(manager+452))=NULL;
    *((void ***)(manager+456))=NULL;
    *((void ***)(manager+460))=prop_vector;
    *((void ***)(manager+464))=prop_vector+PROPS;
    *((void ***)(manager+468))=prop_vector+PROPS;
    *((void ***)(manager+472))=NULL;
    *((void ***)(manager+476))=NULL;
    *((void ***)(manager+480))=NULL;
    *((void **)(base+0x7e3080))=manager;
    CHECK(ReRiffConfigureCullingVisible(force_visual));
    race_culling_props(base);
    CHECK(*((BYTE *)visual[0]+20)==1);
    CHECK(*((BYTE *)visual[1]+20)==0);
    CHECK(visual_calls==1);

    /* A broken prop is never added to the snapshot or re-appended. */
    void *vec[3]={prop_vector,prop_vector+1,prop_vector+PROPS};
    void *snapshot[4],*vtable[4];
    unsigned count=0;
    prop_vector[0]=prop[1];
    vec[1]=prop_vector+1;
    CHECK(race_culling_readd(vec,572,snapshot,vtable,&count,493)==0);
    CHECK(count==0);

    /* An intact prop is snapshotted and re-appended after the game drops it. */
    prop_vector[0]=prop[0];
    vec[1]=prop_vector+1;
    CHECK(race_culling_readd(vec,572,snapshot,vtable,&count,493)==0);
    CHECK(count==1&&snapshot[0]==prop[0]);
    vec[1]=prop_vector;
    CHECK(race_culling_readd(vec,572,snapshot,vtable,&count,493)==1);
    CHECK(vec[1]==prop_vector+1&&prop_vector[0]==prop[0]);

    /* Once intact prop 0 breaks it leaves the snapshot and is not re-appended. */
    *((BYTE *)prop[0]+493)=1;
    vec[1]=prop_vector;
    CHECK(race_culling_readd(vec,572,snapshot,vtable,&count,493)==0);
    CHECK(count==0);

    /* The tier window is expressed in strip blocks and converted to world
     * units. A prop behind that window leaves the snapshot and is not forced;
     * a prop ahead of it remains retained. */
    float *pose=(float *)(base+0x7a4998);
    memset(pose,0,48);pose[0]=1;pose[4]=1;pose[8]=1;
    race_retention_tier=10;race_window_behind=100;race_culling_block_distance=1.0f;
    *((BYTE *)prop[0]+493)=0;
    float *translation=(float *)(visual[0]+76);
    translation[0]=0;translation[1]=0;translation[2]=-200;
    prop_vector[0]=prop[0];prop_vector[1]=prop[1];
    *((void ***)(manager+460))=prop_vector;*((void ***)(manager+464))=prop_vector+2;*((void ***)(manager+468))=prop_vector+2;
    *((BYTE *)visual[0]+20)=0;
    race_culling_props(base);
    CHECK(*((BYTE *)visual[0]+20)==0);
    translation[2]=200;
    race_culling_props(base);
    CHECK(*((BYTE *)visual[0]+20)==1);
    race_retention_tier=0;

    /* The -30 release literal becomes the retained behind window. */
    double *barricade=(double *)(base+0x23afd7),*ramp=(double *)(base+0x23c940);
    *barricade=-30.0;*ramp=-30.0;
    CHECK(race_culling_widen_behind(base,512.0));
    CHECK(*barricade==-512.0&&*ramp==-512.0);
    CHECK(race_culling_widen_behind(base,512.0));
    CHECK(*barricade==-512.0&&*ramp==-512.0);
    CHECK(race_culling_widen_behind(base,300.0));
    CHECK(*barricade==-300.0&&*ramp==-300.0);
    /* Occluder track-crossing helpers. A point on the current road is hidden;
     * a parallel or elevated point is not. */
    BYTE strip_hdr[424]={0};
    race_hide_occluders=TRUE;race_occluder_pose_valid=TRUE;
    race_occluder_pos[0]=race_occluder_pos[1]=race_occluder_pos[2]=0;
    race_occluder_fwd[0]=0;race_occluder_fwd[1]=0;race_occluder_fwd[2]=1;
    *((int *)(strip_hdr+56))=100;
    race_occluder_track_count=5;
    float track[5][3]={{0,0,0},{0,0,20},{0,0,60},{0,0,120},{0,0,240}};
    memcpy(race_occluder_track,track,sizeof(track));
    float near_road[3]={0,0,80},side[3]={20,0,80},high[3]={0,20,80},edge[3]={9,0,80},outside[3]={11,0,80};
    CHECK(race_occluder_track_hit(near_road,4.0f,0.0f,12.0f));
    CHECK(!race_occluder_track_hit(side,4.0f,0.0f,12.0f));
    CHECK(!race_occluder_track_hit(high,3.0f,0.0f,12.0f));
    CHECK(race_occluder_track_hit(high,3.0f,0.0f,60.0f));
    CHECK(race_occluder_track_hit(edge,4.0f,0.0f,12.0f));
    CHECK(!race_occluder_track_hit(outside,4.0f,0.0f,12.0f));
    CHECK(race_occluder_track_hit(outside,4.0f,4.0f,12.0f));
    /* Screen-space line of sight uses the real camera pose. A point over the
     * road is hidden; the same offset far to the side is not. */
    race_occluder_camera_valid=TRUE;
    race_occluder_camera_pos[0]=0;race_occluder_camera_pos[1]=0;race_occluder_camera_pos[2]=-10;
    race_occluder_camera_right[0]=1;race_occluder_camera_right[1]=0;race_occluder_camera_right[2]=0;
    race_occluder_camera_fwd[0]=0;race_occluder_camera_fwd[1]=0;race_occluder_camera_fwd[2]=1;
    race_occluder_camera_fov=90.0f;race_screen_aspect=16.0f/9.0f;
    float screen_road[3]={0,0,50},screen_side[3]={20,0,50},screen_edge[3]={13,0,50},screen_near_side[3]={10,0,50},screen_behind[3]={0,0,-20},screen_high[3]={0,50,50},screen_overhead[3]={0,150,50},screen_below[3]={0,-120,50};
    CHECK(race_occluder_screen_hit(screen_road,0.0f));
    CHECK(!race_occluder_screen_hit(screen_side,0.0f));
    CHECK(!race_occluder_screen_hit(screen_edge,0.0f));
    CHECK(race_occluder_screen_hit(screen_near_side,0.0f));
    CHECK(!race_occluder_screen_hit(screen_behind,0.0f));
    CHECK(race_occluder_screen_hit(screen_high,0.0f));
    CHECK(race_occluder_screen_hit(screen_overhead,0.0f));
    CHECK(!race_occluder_screen_hit(screen_below,0.0f));
    /* Ordinary buildings use the narrow band; track arches use the wide one. */
    float wide_origin[3]={18,0,50};
    CHECK(!race_occluder_screen_hit(wide_origin,0.0f));
    CHECK(race_occluder_screen_hit_extra(wide_origin,0.0f,24.0f));
    BYTE arch_strip[424]={0},arch_blocks[2*88]={0};
    *((int *)(arch_strip+56))=50;
    *((float *)(arch_blocks+76))=40.0f;
    *((float *)(arch_blocks+88+76))=60.0f;
    CHECK(race_structure_strip_near(arch_strip,arch_blocks,arch_blocks+2*88));
    *((int *)(arch_strip+56))=10;
    CHECK(!race_structure_strip_near(arch_strip,arch_blocks,arch_blocks+2*88));
    *((int *)(arch_strip+56))=90;
    CHECK(!race_structure_strip_near(arch_strip,arch_blocks,arch_blocks+2*88));
    RaceRoadChunk protected_chunk={0},behind_chunk={0},outside_chunk={0};
    protected_chunk.start_block=100;protected_chunk.end_block=156;
    behind_chunk.start_block=0;behind_chunk.end_block=56;
    outside_chunk.start_block=400;outside_chunk.end_block=456;
    float zero_sample[3]={0,0,0},good_sample[3]={1,2,3};
    CHECK(!race_occluder_sample_valid(zero_sample));
    CHECK(race_occluder_sample_valid(good_sample));
    CHECK(race_chunk_near_player(&protected_chunk,60));
    CHECK(race_chunk_near_player(&protected_chunk,120));
    CHECK(race_chunk_near_player(&behind_chunk,200));
    CHECK(!race_chunk_near_player(&outside_chunk,60));
    CHECK(!race_chunk_near_player(&protected_chunk,-1));
    BYTE hide_strip[424]={0},hide_custom[180]={0};
    void *hide_rails[9]={0};
    *(void **)(hide_strip+256)=hide_custom;
    for(int i=0;i<9;i++){hide_rails[i]=VirtualAlloc(NULL,132,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);CHECK(hide_rails[i]);*((BYTE *)hide_rails[i]+20)=1;*(void **)(hide_strip+268+i*4)=hide_rails[i];}
    race_culling_force_custom(hide_strip,0);
    CHECK(*((BYTE *)hide_custom+20)==0);
    for(int i=0;i<9;i++)CHECK(*((BYTE *)hide_rails[i]+20)==0);
    RaceRoadChunk loop_chunk={0};
    loop_chunk.start_block=500;loop_chunk.end_block=556;
    CHECK(race_chunk_should_hide(&loop_chunk,100,300.0f,TRUE));
    CHECK(!race_chunk_should_hide(&loop_chunk,100,150.0f,TRUE));
    CHECK(!race_chunk_should_hide(&loop_chunk,100,300.0f,FALSE));
    CHECK(!race_chunk_should_hide(&loop_chunk,450,300.0f,TRUE));
    race_occluder_clear();
    void *marker=(void *)0x1234;
    CHECK(!race_occluder_held(marker,0));
    race_occluder_hold(marker,10);
    CHECK(race_occluder_held(marker,50));
    CHECK(!race_occluder_held(marker,56));
    race_occluder_prune(200);
    CHECK(race_occluder_held_count==0);
    CHECK(race_occluder_foreign(strip_hdr,200.0f));
    CHECK(!race_occluder_foreign(strip_hdr,120.0f));

    /* At the finish the distance estimate can overshoot the last chunk. Use the
     * nearest chunks, not the four-point straight-line fallback. */
    ZeroMemory(&race_culling_road_chunks[0],sizeof(RaceRoadChunk)*2);
    race_culling_road_chunk_count=2;
    race_culling_road_chunks[0].strip=(BYTE *)1;
    race_culling_road_chunks[0].start_block=0;
    race_culling_road_chunks[0].end_block=100;
    race_culling_road_chunks[0].sample_count=1;
    race_culling_road_chunks[0].samples[0][0]=0;race_culling_road_chunks[0].samples[0][1]=0;race_culling_road_chunks[0].samples[0][2]=10;
    race_culling_road_chunks[1].strip=(BYTE *)1;
    race_culling_road_chunks[1].start_block=100;
    race_culling_road_chunks[1].end_block=200;
    race_culling_road_chunks[1].sample_count=1;
    race_culling_road_chunks[1].samples[0][0]=0;race_culling_road_chunks[1].samples[0][1]=0;race_culling_road_chunks[1].samples[0][2]=20;
    /* 3D chunk locator picks the player's physical chunk even when the average
     * distance estimate has drifted by 300+ blocks, and ignores a reversed loop. */
    race_occluder_pos[0]=0;race_occluder_pos[1]=0;race_occluder_pos[2]=12;
    race_occluder_fwd[0]=0;race_occluder_fwd[1]=0;race_occluder_fwd[2]=1;
    race_culling_road_chunks[0].sample_count=2;
    race_culling_road_chunks[0].samples[0][0]=0;race_culling_road_chunks[0].samples[0][1]=0;race_culling_road_chunks[0].samples[0][2]=10;
    race_culling_road_chunks[0].samples[1][0]=0;race_culling_road_chunks[0].samples[1][1]=0;race_culling_road_chunks[0].samples[1][2]=15;
    race_culling_road_chunks[1].sample_count=2;
    race_culling_road_chunks[1].samples[0][0]=0;race_culling_road_chunks[1].samples[0][1]=0;race_culling_road_chunks[1].samples[0][2]=400;
    race_culling_road_chunks[1].samples[1][0]=0;race_culling_road_chunks[1].samples[1][1]=0;race_culling_road_chunks[1].samples[1][2]=420;
    CHECK(race_occluder_locate_block(450)==0);
    /* Reset for finish-overshoot fallback test. */
    race_occluder_pos[0]=0;race_occluder_pos[1]=0;race_occluder_pos[2]=0;
    race_culling_road_chunks[0].sample_count=1;
    race_culling_road_chunks[0].samples[0][2]=10;
    race_culling_road_chunks[1].sample_count=1;
    race_culling_road_chunks[1].samples[0][2]=20;
    race_occluder_block=5000;
    race_occluder_build_track();
    CHECK(race_occluder_track_count==3);
    CHECK(race_occluder_track[0][2]==0.0f);
    CHECK(race_occluder_track[1][2]==10.0f);
    CHECK(race_occluder_track[2][2]==20.0f);
    /* Exact model OBB test: a 60 m wide building whose origin sits 25 m off
     * to the side crosses the road and must hide; a 20 m roadside building
     * whose origin sits 25 m to the side clears the road and must stay visible;
     * a tall tower rising from 60 m below through the road must hide, while a
     * short city block 60 m below must stay visible. */
    race_occluder_pose_valid=TRUE;
    race_occluder_track_count=2;
    race_occluder_track[0][0]=0;race_occluder_track[0][1]=0;race_occluder_track[0][2]=0;
    race_occluder_track[1][0]=0;race_occluder_track[1][1]=0;race_occluder_track[1][2]=100;
    float m_side[12]={1,0,0, 0,1,0, 0,0,1, 25,0,50};
    float wide_size[3]={60,40,20},narrow_size[3]={20,40,20},zero_center[3]={0,0,0};
    CHECK(race_occluder_obb_hit(m_side,wide_size,zero_center,0.0f));
    CHECK(!race_occluder_obb_hit(m_side,narrow_size,zero_center,0.0f));
    float m_below[12]={1,0,0, 0,1,0, 0,0,1, 0,-60,50};
    float tall_size[3]={20,140,20},tall_center[3]={0,70,0};
    float short_size[3]={20,20,20},short_center[3]={0,10,0};
    CHECK(race_occluder_obb_hit(m_below,tall_size,tall_center,0.0f));
    CHECK(!race_occluder_obb_hit(m_below,short_size,short_center,0.0f));
    puts("PASS: broken props clear and the release window follows retention");
    return 0;
}
