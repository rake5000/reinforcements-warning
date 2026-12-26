/* ImGui::Render consumes the main viewport background list before its windows. */
#include <stddef.h>
typedef struct {float x,y;} MarkerVec2;
typedef struct {MarkerVec2 origin,size;} MarkerViewport;
typedef struct {int32_t left,bottom,width,height;} MarkerProjection;
static void *(*viewport_draw_list)(void *,int,const char *);
static void (*draw_polyline)(void *,const MarkerVec2 *,int,uint32_t,int,float);
static void (*draw_line)(void *,const MarkerVec2 *,const MarkerVec2 *,uint32_t,float);
static void (*draw_text)(void *,void *,float,MarkerVec2,uint32_t,const float *,const char *,const char *,float,bool);
static void *(*measure_text)(void*,MarkerVec2*,float,float,float,const char*,const char*,const char**);
static void (*draw_glyph)(void*,void*,float,MarkerVec2,unsigned,unsigned short);
static project_fn project_point;
static bool (*game_menu_open)(void *);
typedef struct {MarkerVec2 pos,uv;uint32_t color;} MarkerDrawVert;
_Static_assert(sizeof(MarkerDrawVert)==20,"ImDrawVert ABI");
typedef struct {unsigned gl_name;MarkerVec2 uv_min,uv_max;} MarkerTexture;
static void (*marker_reserve)(void *,int,int);
static void (*marker_push_texture)(void *,void *);
static void (*marker_pop_texture)(void *);
static int marker_vtx_write,marker_idx_write,marker_vtx_current;
static bool marker_mesh_ready;
static uintptr_t marker_texture_manager_slot;
static unsigned (*marker_texture_load)(void *,const char *,bool);
static const void *(*marker_texture_get)(const void *,unsigned);
static int marker_texture_id_offset,marker_texture_atlas_offset;
static int marker_texture_uv_min_offset,marker_texture_uv_max_offset;
static uintptr_t marker_texture_manager;
static unsigned marker_texture_slot,marker_outline_slot;
static bool marker_texture_attempted;
static MarkerTexture marker_icon,marker_outline;
static const char marker_texture_path[]="data/textures/gui_ingame/token_reinforcements_enemy.dds";
static const char marker_outline_path[]="data/textures/gui_ingame/zone_objective.dds";

static bool marker_field_fits(unsigned size,int offset,unsigned width){
    return offset>=0&&(unsigned)offset<=size&&width<=size-(unsigned)offset;
}
// TextureManagerImpl::Get returns the OpenGL name in Texture::id.
// Submit the original planar mesh through ImGui's existing texture/vertex
// buffers rather than creating world entities or submitting a black square.
static void resolve_marker_texture(const DK2ML_API *loader){
    marker_mesh_ready=false;
    marker_texture_manager_slot=0;marker_texture_manager=0;
    marker_texture_slot=marker_outline_slot=0;marker_texture_attempted=false;
    marker_icon.gl_name=marker_outline.gl_name=0;
    if(!modern_profile||!loader->GetTypeSize)return;
    marker_reserve=(void *)loader->ResolveSymbol("?PrimReserve@ImDrawList@@QEAAXHH@Z");
    marker_push_texture=(void *)loader->ResolveSymbol("?PushTextureID@ImDrawList@@QEAAXPEAX@Z");
    marker_pop_texture=(void *)loader->ResolveSymbol("?PopTextureID@ImDrawList@@QEAAXXZ");
    if(!marker_reserve)marker_reserve=(void *)loader->ResolveSymbol("ImDrawList::PrimReserve");
    if(!marker_push_texture)marker_push_texture=(void *)loader->ResolveSymbol("ImDrawList::PushTextureID");
    if(!marker_pop_texture)marker_pop_texture=(void *)loader->ResolveSymbol("ImDrawList::PopTextureID");
    if(!marker_reserve||!marker_push_texture||!marker_pop_texture)return;
    const unsigned vert_size=loader->GetTypeSize("ImDrawVert");
    const unsigned idx_size=loader->GetTypeSize("ImDrawIdx");
    const unsigned list_size=loader->GetTypeSize("ImDrawList");
    if(vert_size!=sizeof(MarkerDrawVert)||(idx_size&&idx_size!=sizeof(uint16_t))||
       loader->GetFieldOffset("ImDrawVert","pos")!=(int)offsetof(MarkerDrawVert,pos)||
       loader->GetFieldOffset("ImDrawVert","uv")!=(int)offsetof(MarkerDrawVert,uv)||
       loader->GetFieldOffset("ImDrawVert","col")!=(int)offsetof(MarkerDrawVert,color))return;
    marker_vtx_write=loader->GetFieldOffset("ImDrawList","_VtxWritePtr");
    marker_idx_write=loader->GetFieldOffset("ImDrawList","_IdxWritePtr");
    marker_vtx_current=loader->GetFieldOffset("ImDrawList","_VtxCurrentIdx");
    if(!marker_field_fits(list_size,marker_vtx_write,sizeof(void *))||
       !marker_field_fits(list_size,marker_idx_write,sizeof(void *))||
       !marker_field_fits(list_size,marker_vtx_current,sizeof(unsigned)))return;
    marker_texture_manager_slot=(uintptr_t)loader->ResolveSymbol("g_textureManager");
    marker_texture_load=(void *)loader->ResolveSymbol("?Load@TextureManagerImpl@@UEAAIPEBD_N@Z");
    marker_texture_get=(void *)loader->ResolveSymbol("?Get@TextureManagerImpl@@UEBAPEBUTexture@@I@Z");
    if(!marker_texture_load)marker_texture_load=(void *)loader->ResolveSymbol("TextureManagerImpl::Load");
    if(!marker_texture_get)marker_texture_get=(void *)loader->ResolveSymbol("TextureManagerImpl::Get");
    const unsigned size=loader->GetTypeSize("Texture");
    marker_texture_id_offset=loader->GetFieldOffset("Texture","id");
    marker_texture_atlas_offset=loader->GetFieldOffset("Texture","bAtlassed");
    marker_texture_uv_min_offset=loader->GetFieldOffset("Texture","atlasCoordsMin");
    marker_texture_uv_max_offset=loader->GetFieldOffset("Texture","atlasCoordsMax");
    if(!marker_texture_manager_slot||!marker_texture_load||!marker_texture_get||
       !marker_field_fits(size,marker_texture_id_offset,sizeof(unsigned))||
       !marker_field_fits(size,marker_texture_atlas_offset,sizeof(unsigned char))||
       !marker_field_fits(size,marker_texture_uv_min_offset,sizeof(MarkerVec2))||
       !marker_field_fits(size,marker_texture_uv_max_offset,sizeof(MarkerVec2)))return;
    marker_mesh_ready=true;
}
static void marker_texture_info(uintptr_t manager,unsigned slot,MarkerTexture *out){
    out->gl_name=0;
    if(!slot)return;
    uintptr_t tex=(uintptr_t)marker_texture_get((void *)manager,slot);
    unsigned name=0;unsigned char atlassed=0;
    MarkerVec2 uv_min={0,0},uv_max={1,1};
    if(!tex||!read_memory(tex+marker_texture_id_offset,&name,sizeof name)||!name||
       !read_memory(tex+marker_texture_atlas_offset,&atlassed,sizeof atlassed))return;
    if(atlassed&&(!read_memory(tex+marker_texture_uv_min_offset,&uv_min,sizeof uv_min)||
                  !read_memory(tex+marker_texture_uv_max_offset,&uv_max,sizeof uv_max)))return;
    if(!isfinite(uv_min.x)||!isfinite(uv_min.y)||!isfinite(uv_max.x)||!isfinite(uv_max.y))return;
    *out=(MarkerTexture){name,uv_min,uv_max};
}
static void refresh_marker_texture(void){
    marker_icon.gl_name=marker_outline.gl_name=0;
    if(!marker_mesh_ready)return;
    uintptr_t manager=0;
    if(!read_memory(marker_texture_manager_slot,&manager,sizeof manager)||!manager)return;
    if(manager!=marker_texture_manager){
        marker_texture_manager=manager;
        marker_texture_attempted=false;marker_texture_slot=marker_outline_slot=0;
    }
    if(!marker_texture_attempted){
        marker_texture_attempted=true;
        marker_texture_slot=marker_texture_load((void *)manager,marker_texture_path,true);
        marker_outline_slot=marker_texture_load((void *)manager,marker_outline_path,true);
        if(native_api&&native_api->Log)
            native_api->Log("Reinforcements Warning: native marker textures token=%u outline=%u.",
                marker_texture_slot,marker_outline_slot);
    }
    // Read the current GPU names so texture reloads do not leave stale IDs.
    marker_texture_info(manager,marker_texture_slot,&marker_icon);
    marker_texture_info(manager,marker_outline_slot,&marker_outline);
}

/* World-camera projection, extracted from the tested QOL 1.13 approach.

 * The caller must supply audited matrices and viewport data. Deliberately

 * not used by the existing 112 native rendering path. */

static inline bool marker_project_world(const float world[3],const float view[16],

                                        const float projection[16],const MarkerProjection *viewport,

                                        MarkerVec2 *out){

    float eye[4],clip[4];

    for(unsigned i=0;i<4;i++)

        eye[i]=view[i*4]*world[0]+view[i*4+1]*world[1]+view[i*4+2]*world[2]+view[i*4+3];

    for(unsigned i=0;i<4;i++)

        clip[i]=projection[i*4]*eye[0]+projection[i*4+1]*eye[1]+projection[i*4+2]*eye[2]+projection[i*4+3]*eye[3];

    if(!isfinite(clip[3])||clip[3]<=0||viewport->width<=0||viewport->height<=0)return false;

    out->x=viewport->left+viewport->width*(0.5f*(clip[0]/clip[3]+1.0f));

    out->y=viewport->bottom+viewport->height*(0.5f*(clip[1]/clip[3]+1.0f));

    return isfinite(out->x)&&isfinite(out->y)&&fabsf(out->x)<=32768&&fabsf(out->y)<=32768;

}



static bool marker_screen(uintptr_t client,const MarkerViewport *view,const MarkerProjection *projection,
                          const float position[3],MarkerVec2 *out){
    MarkerVec2 point;
    if(modern_profile){
        float matrices_view[16],matrices_projection[16];
        uintptr_t camera=client+0x107294;
        if(!read_memory(camera+48,matrices_view,sizeof matrices_view)||
           !read_memory(camera+180,matrices_projection,sizeof matrices_projection)||
           !marker_project_world(position,matrices_view,matrices_projection,projection,&point))
            return false;
        out->y=view->origin.y+view->size.y-point.y;
    }else{
        float screen[2];
        project_point((void *)client,screen,position);
        if(!isfinite(screen[0])||!isfinite(screen[1])||fabsf(screen[0])>32768||fabsf(screen[1])>32768)
            return false;
        point.x=screen[0];
        out->y=view->origin.y+projection->bottom+projection->height-screen[1];
    }
    out->x=view->origin.x+point.x;
    return true;
}

// Planar geometry and UVs from stock token_diamond.khm (4 vertices,
// 2 triangles) and token_diamond_outline.khm (8 vertices, 8 triangles).
// These are the game's original metre dimensions and UV mapping, not a
// resized square image. Vertices are submitted at the stock briefing
// tokens' 2.005/2.006 m render heights, without adding map entities.
typedef struct {float x,z,u,v;} MarkerMeshVert;
#define TOKEN_UV_EDGE .06044245f
#define TOKEN_UV_FAR .93955755f
#define OUTLINE_OUTER .57372171f
#define OUTLINE_INNER .49701792f
static const MarkerMeshVert token_mesh[]={
    {-.5f,0,TOKEN_UV_EDGE,.5f},
    {0,.5f,.5f,TOKEN_UV_EDGE},
    {.5f,0,TOKEN_UV_FAR,.5f},
    {0,-.5f,.5f,TOKEN_UV_FAR}
};
static const uint16_t token_indices[]={0,1,2,2,3,0};
static const MarkerMeshVert outline_mesh[]={
    {-OUTLINE_INNER,0,.12566727f,.5f},
    {0,OUTLINE_OUTER,.5f,TOKEN_UV_EDGE},
    {0,OUTLINE_INNER,.5f,.12566733f},
    {OUTLINE_OUTER,0,TOKEN_UV_FAR,.5f},
    {OUTLINE_INNER,0,.87433285f,.5f},
    {0,-OUTLINE_OUTER,.5f,TOKEN_UV_FAR},
    {0,-OUTLINE_INNER,.5f,.87433273f},
    {-OUTLINE_OUTER,0,TOKEN_UV_EDGE,.5f}
};
static const uint16_t outline_indices[]={0,1,2,2,3,4,4,5,6,6,7,0,0,7,1,2,1,3,4,3,5,6,5,7};
#undef TOKEN_UV_EDGE
#undef TOKEN_UV_FAR
#undef OUTLINE_OUTER
#undef OUTLINE_INNER
typedef struct {float view[16],projection[16];MarkerVec2 right;} MarkerMeshCamera;
// The first row of the live view matrix is camera-right in world space.
// Rotate the flat marker about its own center, keeping the stock heights,
// geometry and UVs. This is independent of whichever mod controls the camera.
static MarkerVec2 marker_camera_right(const float view[16]){
    const float length=hypotf(view[0],view[2]);
    if(isfinite(length)&&length>0.0001f)
        return (MarkerVec2){view[0]/length,view[2]/length};
    return (MarkerVec2){1,0};
}
static bool project_marker_point(uintptr_t client,const MarkerViewport *view,const MarkerProjection *projection,
        const MarkerMeshCamera *camera,const float world[3],MarkerVec2 *out){
    if(!modern_profile)return marker_screen(client,view,projection,world,out);
    MarkerVec2 point;
    if(!marker_project_world(world,camera->view,camera->projection,projection,&point))return false;
    *out=(MarkerVec2){view->origin.x+point.x,view->origin.y+view->size.y-point.y};
    return true;
}
static bool project_marker_mesh(uintptr_t client,const MarkerViewport *view,const MarkerProjection *projection,
        const MarkerMeshCamera *camera,const float position[3],float height,const MarkerMeshVert *mesh,unsigned count,
        const MarkerTexture *texture,uint32_t color,MarkerDrawVert *out){
    for(unsigned i=0;i<count;++i){
        const float x=mesh[i].x,z=mesh[i].z;
        const MarkerVec2 right=camera->right;
        float world[]={position[0]+right.x*x-right.y*z,position[1]+height,
                       position[2]+right.y*x+right.x*z};
        if(!project_marker_point(client,view,projection,camera,world,&out[i].pos))return false;
        out[i].uv=(MarkerVec2){
            texture->uv_min.x+mesh[i].u*(texture->uv_max.x-texture->uv_min.x),
            texture->uv_min.y+mesh[i].v*(texture->uv_max.y-texture->uv_min.y)};
        out[i].color=color;
    }
    return true;
}
static void submit_marker_mesh(void *list,const MarkerTexture *texture,const MarkerDrawVert *vertices,
                               unsigned count,const uint16_t *indices,unsigned index_count){
    unsigned char *data=list;
    // Same sequence as ImDrawList::PrimWriteVtx/PrimWriteIdx. PrimReserve
    // owns allocation and draw-command accounting; the native backend draws
    // the appended indexed triangles with its normal render state.
    marker_push_texture(list,(void *)(uintptr_t)texture->gl_name);
    marker_reserve(list,(int)index_count,(int)count);
    MarkerDrawVert **vtx=(MarkerDrawVert **)(data+marker_vtx_write);
    uint16_t **idx=(uint16_t **)(data+marker_idx_write);
    unsigned *current=(unsigned *)(data+marker_vtx_current);
    memcpy(*vtx,vertices,count*sizeof *vertices);
    for(unsigned i=0;i<index_count;++i)(*idx)[i]=(uint16_t)(*current+indices[i]);
    *vtx+=count;*idx+=index_count;*current+=count;
    marker_pop_texture(list);
}
typedef enum { MARKER_NATIVE_UNAVAILABLE,MARKER_NATIVE_HIDDEN,MARKER_NATIVE_DRAWN } NativeMarkerResult;
static NativeMarkerResult draw_native_marker(void *list,uintptr_t client,const MarkerViewport *view,
        const MarkerProjection *projection,const Entry *entry,MarkerVec2 *center,float *label_offset){
    if(!marker_mesh_ready||!marker_icon.gl_name||!marker_outline.gl_name)return MARKER_NATIVE_UNAVAILABLE;
    // There are only twelve vertices. Never wrap the current 16-bit index.
    unsigned current=*(unsigned *)((unsigned char *)list+marker_vtx_current);
    if(current>UINT16_MAX-12u)return MARKER_NATIVE_UNAVAILABLE;
    MarkerDrawVert body[4],outline[8];
    MarkerMeshCamera camera={.right={1,0}};
    // Read the same matrices as marker_screen just once per marker.
    if(modern_profile&&(!read_memory(client+0x107294+48,camera.view,sizeof camera.view)||
       !read_memory(client+0x107294+180,camera.projection,sizeof camera.projection)))return MARKER_NATIVE_UNAVAILABLE;
    if(modern_profile)camera.right=marker_camera_right(camera.view);
    float world[]={entry->position[0],entry->position[1]+2.006f,entry->position[2]};
    if(!project_marker_point(client,view,projection,&camera,world,center)||
       !project_marker_mesh(client,view,projection,&camera,entry->position,2.006f,token_mesh,4,&marker_icon,0xffffffff,body)||
       !project_marker_mesh(client,view,projection,&camera,entry->position,2.007f,outline_mesh,8,&marker_outline,0xaf0079f7,outline))
        return MARKER_NATIVE_UNAVAILABLE;
    float left=outline[0].pos.x,right=left,top=outline[0].pos.y,bottom=top;
    for(unsigned i=1;i<8;++i){
        left=fminf(left,outline[i].pos.x);right=fmaxf(right,outline[i].pos.x);
        top=fminf(top,outline[i].pos.y);bottom=fmaxf(bottom,outline[i].pos.y);
    }
    if(right<view->origin.x||bottom<view->origin.y||
       left>view->origin.x+view->size.x||top>view->origin.y+view->size.y)return MARKER_NATIVE_HIDDEN;
    submit_marker_mesh(list,&marker_icon,body,4,token_indices,6);
    // Exact diffuseColor="f77900AF" from the native highlight_token XML.
    submit_marker_mesh(list,&marker_outline,outline,8,outline_indices,24);
    *label_offset=bottom-center->y+2;
    return MARKER_NATIVE_DRAWN;
}

typedef struct {
    LiveWave selected;
    unsigned pending_count;
    const char *status;
    bool mixed_status;
} MarkerWave;

static const char *wave_status(const LiveWave *wave){
    if(!wave->trigger)return "Pending";
    if(wave->referenced&&!wave->enabled)return "On signal";
    // Trigger flag order in the shipped table starts with combat, rescue, area, map.
    switch(wave->flags&0xf){
    case 1:return "On combat";
    case 2:return "On rescue";
    case 4:return "On entry";
    case 8:return wave->referenced?"On signal":"On start";
    case 0:
        if(wave->referenced)return "On signal";
        if(wave->flags&0x1e0)return "On entry";
        return "Pending";
    default:return "Multiple triggers";
    }
}

static void consider_wave(MarkerWave *marker,LiveWave wave){
    const char *status=wave_status(&wave);
    if(!marker->pending_count){
        marker->status=status;
        marker->selected=wave;
    }else{
        if(strcmp(marker->status,status))marker->mixed_status=true;
        if(wave.remaining_ms>=0 && (marker->selected.remaining_ms<0 ||
                                   wave.remaining_ms<marker->selected.remaining_ms))
            marker->selected=wave;
    }
    ++marker->pending_count;
}

static void format_marker_labels(const MarkerWave *marker,char first[64],char second[64]){
    const LiveWave *wave=&marker->selected;
    first[0]=second[0]=0;
    bool scheduled=wave->remaining_ms>=0;
    bool identified=wave->trigger&&(scheduled||marker->pending_count==1);
    if(scheduled && show_countdown)snprintf(first,64,"%ds",(wave->remaining_ms+999)/1000);
    if(!scheduled && show_trigger_labels)snprintf(first,64,"%s",marker->mixed_status?"Multiple triggers":marker->status);
    if(show_wave_size&&identified){
        unsigned count=discovery_hostile_count(wave->trigger);
        count=UINT32_MAX-count<wave->spawner_count?UINT32_MAX:count+wave->spawner_count;
        if(count){
            size_t used=strlen(first);
            snprintf(first+used,64-used,"%s%u %s",used?" \xc2\xb7 ":"",count,count==1?"enemy":"enemies");
        }
    }
    if(show_repeat&&identified){
        if(wave->repeat_ms<0)snprintf(second,64,"One wave");
        else if(wave->repeat_ms>0)
            snprintf(second,64,wave->spawner_count?"Rearm delay: %.3gs":"Repeats every %.3gs",wave->repeat_ms/1000.0);
    }
}

static void marker_label(void *list,void *font,const MarkerViewport *view,MarkerVec2 center,
                         const char *label,float offset){
    if(!*label||!font)return;
    if(modern_profile){
        const float size=15;
        wchar_t chars[64];
        int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,label,-1,chars,64);
        if(length<=1)return;
        MarkerVec2 extent={0};
        measure_text(font,&extent,size,INFINITY,0,label,NULL,NULL);
        MarkerVec2 pos={center.x-extent.x*0.5f,center.y+offset};
        for(int i=0;i<length-1;++i){
            MarkerVec2 shadow={pos.x+1,pos.y+1},advance={0};
            draw_glyph(font,list,size,shadow,0xff121016,chars[i]);
            draw_glyph(font,list,size,pos,0xffe1f0ff,chars[i]);
            char glyph[5]={0};
            if(WideCharToMultiByte(CP_UTF8,0,&chars[i],1,glyph,4,NULL,NULL)){
                measure_text(font,&advance,size,INFINITY,0,glyph,NULL,NULL);
                pos.x+=advance.x;
            }
        }
        return;
    }
    const float clip[]={view->origin.x,view->origin.y,view->origin.x+view->size.x,view->origin.y+view->size.y};
    size_t length=strlen(label);
    size_t characters=0;
    for(size_t i=0;i<length;++i)if(((unsigned char)label[i]&0xc0)!=0x80)++characters;
    MarkerVec2 pos={center.x-characters*4.0f,center.y+offset};
    MarkerVec2 shadow={pos.x+1,pos.y+1};
    draw_text(font,list,15,shadow,0xff121016,clip,label,label+length,0,false);
    draw_text(font,list,15,pos,0xffe1f0ff,clip,label,label+length,0,false);
}

static void draw_map_marker(void *list,void *font,uintptr_t client,const MarkerViewport *view,
                            const MarkerProjection *projection,const Entry *entry,const MarkerWave *wave){
    const uint32_t edge=0xff090a30,red=0xff3a50ff;
    MarkerVec2 center;
    float label_offset=12;
    NativeMarkerResult native=draw_native_marker(list,client,view,projection,entry,&center,&label_offset);
    if(native==MARKER_NATIVE_HIDDEN)return;
    if(native==MARKER_NATIVE_UNAVAILABLE){
        if(!marker_screen(client,view,projection,entry->position,&center))return;
        const float extent=15;
        if(center.x+extent<view->origin.x||center.y+extent<view->origin.y||
           center.x-extent>view->origin.x+view->size.x||center.y-extent>view->origin.y+view->size.y)return;
        const MarkerVec2 points[]={
            {center.x,center.y-11},{center.x+11,center.y},
            {center.x,center.y+11},{center.x-11,center.y}
        };
        draw_polyline(list,points,4,edge,1,4.0f);
        draw_polyline(list,points,4,red,1,1.8f);
        const MarkerVec2 a={center.x,center.y-5},b={center.x,center.y+1};
        const MarkerVec2 c={center.x,center.y+3},d={center.x,center.y+5};
        draw_line(list,&a,&b,red,1.8f);
        draw_line(list,&c,&d,red,1.8f);
    }
    if(font){
        char first[64],second[64];
        format_marker_labels(wave,first,second);
        marker_label(list,font,view,center,first,label_offset);
        marker_label(list,font,view,center,second,label_offset+16);
    }
}

static bool marker_menu_blocks_render(void){
    // Use the same game GUI singleton as Cursor Hotkeys. Tactical pause is
    // separate from Escape and should still display reinforcement markers.
    uintptr_t gui=0;
    return !read_memory(gui_slot,&gui,sizeof gui)||!gui||game_menu_open((void *)gui);
}

static int marker_render_pre(DK2ML_Regs *regs,void *user){
    (void)regs;(void)user;
    if(!overlay_enabled)return DK2ML_CALL_ORIGINAL;
    uintptr_t client,server=0,context=0,viewports=0,viewport=0;
    uintptr_t map;
    int32_t frame=0,rendered=0,now=-1,viewport_count=0;
    MarkerViewport view;
    MarkerProjection projection;
    if(!active_native_map(&client,&map)){
        scan_native_map(0,0);
        return DK2ML_CALL_ORIGINAL;
    }
    if(marker_menu_blocks_render())return DK2ML_CALL_ORIGINAL;
    if(!read_memory(server_slot,&server,sizeof server)||!server||
       !read_memory(server+8,&now,sizeof now)||
       !read_memory(client+(modern_profile?0x107584:0x10755c),&projection,sizeof projection)||projection.height<=0||
       // Verified RIP-relative ImGui context slot and fields used by ImGui::Render.
       !read_memory(imgui_slot,&context,sizeof context)||!context||
       !read_memory(context+0x3da8,&frame,sizeof frame)||frame<=0||
       !read_memory(context+0x3db0,&rendered,sizeof rendered)||frame==rendered||
       !read_memory(context+0x4028,&viewport_count,sizeof viewport_count)||viewport_count<1||
       !read_memory(context+0x4030,&viewports,sizeof viewports)||
       !read_memory(viewports,&viewport,sizeof viewport)||
       !read_memory(viewport ? viewport+4 : 0,&view,sizeof view)||
       !isfinite(view.origin.x)||!isfinite(view.origin.y)||
       !isfinite(view.size.x)||!isfinite(view.size.y)||view.size.x<=0||view.size.y<=0)
        return DK2ML_CALL_ORIGINAL;
    scan_native_map(map,server);
    void *list=NULL,*font=NULL;
    for(unsigned i=0;i<entry_count;++i){
        const Entry *entry=&entries[i];
        MarkerWave marker={0};
        for(uint32_t j=0;j<entry->count;++j){
            LiveWave wave;
            if(read_live_wave(server,&sources[entry->first+j],now,&wave))consider_wave(&marker,wave);
        }
        if(!marker.pending_count)continue;
        if(!list){
            uintptr_t shared=0;
            list=viewport_draw_list((void *)viewport,0,"##ReinforcementMap");
            if(!list)break;
            refresh_marker_texture();
            if(read_memory((uintptr_t)list+0x38,&shared,sizeof shared)&&shared)
                read_memory(shared+8,&font,sizeof font);
        }
        draw_map_marker(list,font,client,&view,&projection,entry,&marker);
    }
    return DK2ML_CALL_ORIGINAL;
}

static void *resolve_marker_render(const DK2ML_API *loader){
    void *render=loader->ResolveSymbol("ImGui::Render");
    viewport_draw_list=(void *)loader->ResolveSymbol("GetViewportDrawList");
    draw_polyline=(void *)loader->ResolveSymbol("ImDrawList::AddPolyline");
    draw_line=(void *)loader->ResolveSymbol("ImDrawList::AddLine");
    draw_text=modern_profile?NULL:(void *)loader->ResolveSymbol("ImFont::RenderText");
    game_menu_open=(void *)loader->ResolveSymbol("GameGUI::IsAnyMenuOpened");
    project_point=modern_profile?NULL:(void *)loader->ResolveSymbol("GameClient::ConvertMapToScreenCoords");
    if(!render||!viewport_draw_list||!draw_polyline||!draw_line||!game_menu_open)
        return NULL;
    if(modern_profile){
        const NativeModernProfile *profile=modern_profile;
        measure_text=(void *)loader->ResolveSymbol("ImFont::CalcTextSizeA");
        draw_glyph=(void *)loader->ResolveSymbol("ImFont::RenderChar");
        uintptr_t measure=(uintptr_t)measure_text,glyph=(uintptr_t)draw_glyph;
        if((uintptr_t)render!=image+profile->render||(uintptr_t)viewport_draw_list!=image+profile->viewport_list||
           (uintptr_t)draw_polyline!=image+profile->polyline||(uintptr_t)draw_line!=image+profile->line||
           (uintptr_t)game_menu_open!=image+profile->menu||
           measure<=image||measure-image>=profile->image_size||
           glyph<=image||glyph-image>=profile->image_size||measure==glyph||
           measure!=image+profile->measure||glyph!=image+profile->glyph){
            loader->Log("Reinforcements Warning: %u rendering bindings differ.",profile->version);
            return NULL;
        }
    }
    if(!modern_profile && ((uintptr_t)render!=image+0x2d5bc0||(uintptr_t)viewport_draw_list!=image+0x2d1cc0||
       (uintptr_t)draw_polyline!=image+0x2edcd0||(uintptr_t)draw_line!=image+0x2efee0||
       (uintptr_t)draw_text!=image+0x2f49d0||(uintptr_t)game_menu_open!=image+0xfb320||(uintptr_t)project_point!=image+0x184d70))
        return NULL;
    resolve_marker_texture(loader);
    if(modern_profile&&!marker_mesh_ready)loader->Log("Reinforcements Warning: native icon bindings unavailable; retaining previous marker.");
    return render;
}

static bool install_marker_render(const DK2ML_API *loader,void *render){
    return loader->CreateSafeHook(render,marker_render_pre,NULL,NULL)==DK2ML_OK &&
           loader->EnableHook(render)==DK2ML_OK;
}
