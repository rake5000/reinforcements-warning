/* ImGui::Render consumes the main viewport background list before its windows. */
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
static void (*draw_image)(void *,void *,const MarkerVec2 *,const MarkerVec2 *,
                          const MarkerVec2 *,const MarkerVec2 *,uint32_t);
static uintptr_t marker_texture_manager_slot;
static unsigned (*marker_texture_load)(void *,const char *,bool);
static const void *(*marker_texture_get)(const void *,unsigned);
static int marker_texture_id_offset,marker_texture_atlas_offset;
static int marker_texture_uv_min_offset,marker_texture_uv_max_offset;
static uintptr_t marker_texture_manager;
static unsigned marker_texture_slot;
static bool marker_texture_attempted;
static struct {unsigned gl_name;MarkerVec2 uv_min,uv_max;} marker_icon;
static const char marker_texture_path[]="data/textures/gui_ingame/token_reinforcements_enemy.dds";

// The engine's texture slot is not an ImGui texture ID. TextureManagerImpl::Get
// returns a Texture whose id field is the OpenGL name passed to glBindTexture.
// The native ImGui OpenGL backend accepts that same name, including atlas UVs.
static void resolve_marker_texture(const DK2ML_API *loader){
    draw_image=NULL;
    marker_texture_manager_slot=0;marker_texture_manager=0;
    marker_texture_slot=0;marker_texture_attempted=false;marker_icon.gl_name=0;
    if(!modern_profile||!loader->GetTypeSize)return;
    void *add_image=loader->ResolveSymbol("?AddImage@ImDrawList@@QEAAXPEAXAEBUImVec2@@111I@Z");
    if(!add_image)add_image=loader->ResolveSymbol("ImDrawList::AddImage");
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
    const int offsets[]={marker_texture_id_offset,marker_texture_atlas_offset,
                         marker_texture_uv_min_offset,marker_texture_uv_max_offset};
    const unsigned widths[]={sizeof(unsigned),sizeof(unsigned char),sizeof(MarkerVec2),sizeof(MarkerVec2)};
    if(!add_image||!marker_texture_manager_slot||!marker_texture_load||!marker_texture_get)return;
    for(unsigned i=0;i<4;++i)
        if(offsets[i]<0||(unsigned)offsets[i]>size||widths[i]>size-(unsigned)offsets[i])return;
    draw_image=add_image;
}
static void refresh_marker_texture(void){
    marker_icon.gl_name=0;
    if(!draw_image)return;
    uintptr_t manager=0;
    if(!read_memory(marker_texture_manager_slot,&manager,sizeof manager)||!manager)return;
    if(manager!=marker_texture_manager){
        marker_texture_manager=manager;
        marker_texture_attempted=false;marker_texture_slot=0;
    }
    // Cache one native resource reference for the process; the manager owns
    // its lifetime and handles texture reloads. Read the current GL name each
    // frame rather than caching the GPU object through a reload.
    if(!marker_texture_attempted){
        marker_texture_attempted=true;
        marker_texture_slot=marker_texture_load((void *)manager,marker_texture_path,true);
        if(native_api&&native_api->Log)
            native_api->Log("Reinforcements Warning: %s stock reinforcement icon.",
                marker_texture_slot?"loaded":"could not load");
    }
    if(!marker_texture_slot)return;
    uintptr_t tex=(uintptr_t)marker_texture_get((void *)manager,marker_texture_slot);
    if(!tex)return;
    unsigned name=0;unsigned char atlassed=0;
    MarkerVec2 uv_min={0,0},uv_max={1,1};
    if(!read_memory(tex+marker_texture_id_offset,&name,sizeof name)||!name||
       !read_memory(tex+marker_texture_atlas_offset,&atlassed,sizeof atlassed))return;
    if(atlassed&&(!read_memory(tex+marker_texture_uv_min_offset,&uv_min,sizeof uv_min)||
                  !read_memory(tex+marker_texture_uv_max_offset,&uv_max,sizeof uv_max)))return;
    if(!isfinite(uv_min.x)||!isfinite(uv_min.y)||!isfinite(uv_max.x)||!isfinite(uv_max.y))return;
    marker_icon.gl_name=name;marker_icon.uv_min=uv_min;marker_icon.uv_max=uv_max;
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
    if(!marker_screen(client,view,projection,entry->position,&center))return;
    const float extent=15;
    if(center.x+extent<view->origin.x||center.y+extent<view->origin.y||
       center.x-extent>view->origin.x+view->size.x||center.y-extent>view->origin.y+view->size.y)return;
    const bool native_icon=draw_image&&marker_icon.gl_name;
    if(native_icon){
        const MarkerVec2 min={center.x-14,center.y-14},max={center.x+14,center.y+14};
        draw_image(list,(void *)(uintptr_t)marker_icon.gl_name,&min,&max,
                   &marker_icon.uv_min,&marker_icon.uv_max,0xffffffff);
    }else{
        // Keep the existing warning visible if the native image is unavailable.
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
        marker_label(list,font,view,center,first,native_icon?16:12);
        marker_label(list,font,view,center,second,native_icon?32:28);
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
    if(modern_profile&&!draw_image)loader->Log("Reinforcements Warning: native icon bindings unavailable; retaining previous marker.");
    return render;
}

static bool install_marker_render(const DK2ML_API *loader,void *render){
    return loader->CreateSafeHook(render,marker_render_pre,NULL,NULL)==DK2ML_OK &&
           loader->EnableHook(render)==DK2ML_OK;
}
