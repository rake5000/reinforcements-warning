/* ImGui::Render consumes the main viewport background list before its windows. */
typedef struct {float x,y;} MarkerVec2;
typedef struct {MarkerVec2 origin,size;} MarkerViewport;
typedef struct {int32_t left,bottom,width,height;} MarkerProjection;
static void *(*viewport_draw_list)(void *,int,const char *);
static void (*draw_polyline)(void *,const MarkerVec2 *,int,uint32_t,int,float);
static void (*draw_line)(void *,const MarkerVec2 *,const MarkerVec2 *,uint32_t,float);
static void (*draw_text)(void *,void *,float,MarkerVec2,uint32_t,const float *,const char *,const char *,float,bool);
static project_fn project_point;
static bool (*game_menu_open)(void *);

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
    float point[2];
    project_point((void *)client,point,position);
    if(!isfinite(point[0])||!isfinite(point[1])||fabsf(point[0])>32768||fabsf(point[1])>32768)
        return false;
    // The existing game projection is in client pixels with its origin at bottom left.
    out->x=view->origin.x+point[0];
    out->y=view->origin.y+projection->bottom+projection->height-point[1];
    return true;
}

static void marker_label(void *list,void *font,const MarkerViewport *view,MarkerVec2 center,int32_t seconds){
    if(seconds<0||!font)return;
    const float clip[]={view->origin.x,view->origin.y,view->origin.x+view->size.x,view->origin.y+view->size.y};
    char label[24];
    int length=snprintf(label,sizeof label,"%ds",seconds);
    if(length<=0||length>=(int)sizeof label)return;
    MarkerVec2 pos={center.x-length*4.0f,center.y+12};
    MarkerVec2 shadow={pos.x+1,pos.y+1};
    draw_text(font,list,15,shadow,0xff121016,clip,label,label+length,0,false);
    draw_text(font,list,15,pos,0xffe1f0ff,clip,label,label+length,0,false);
}

static void draw_map_marker(void *list,void *font,uintptr_t client,const MarkerViewport *view,
                            const MarkerProjection *projection,const Entry *entry,int32_t seconds){
    const uint32_t edge=0xff090a30,red=0xff3a50ff;
    MarkerVec2 center;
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
    marker_label(list,font,view,center,seconds);
}

static bool marker_menu_blocks_render(void){
    // Use the same game GUI singleton as Cursor Hotkeys. Tactical pause is
    // separate from Escape and should still display reinforcement markers.
    uintptr_t gui=0;
    return !read_memory(image+0xfe71a8,&gui,sizeof gui)||!gui||game_menu_open((void *)gui);
}

static int marker_render_pre(DK2ML_Regs *regs,void *user){
    (void)regs;(void)user;
    if(!overlay_enabled)return DK2ML_CALL_ORIGINAL;
    uintptr_t client,server=0,context=0,viewports=0,viewport=0;
    char path[PATH_CAP];
    int32_t frame=0,rendered=0,now=-1,viewport_count=0;
    MarkerViewport view;
    MarkerProjection projection;
    if(!active_map(&client,path)){
        scan_map("");
        return DK2ML_CALL_ORIGINAL;
    }
    if(marker_menu_blocks_render())return DK2ML_CALL_ORIGINAL;
    if(!read_memory(image+0xff2838,&server,sizeof server)||!server||
       !read_memory(server+8,&now,sizeof now)||
       !read_memory(client+0x10755c,&projection,sizeof projection)||projection.height<=0||
       // Verified RIP-relative ImGui context slot and fields used by ImGui::Render.
       !read_memory(image+0xff2d48,&context,sizeof context)||!context||
       !read_memory(context+0x3da8,&frame,sizeof frame)||frame<=0||
       !read_memory(context+0x3db0,&rendered,sizeof rendered)||frame==rendered||
       !read_memory(context+0x4028,&viewport_count,sizeof viewport_count)||viewport_count<1||
       !read_memory(context+0x4030,&viewports,sizeof viewports)||
       !read_memory(viewports,&viewport,sizeof viewport)||
       !read_memory(viewport ? viewport+4 : 0,&view,sizeof view)||
       !isfinite(view.origin.x)||!isfinite(view.origin.y)||
       !isfinite(view.size.x)||!isfinite(view.size.y)||view.size.x<=0||view.size.y<=0)
        return DK2ML_CALL_ORIGINAL;
    scan_map(path);
    void *list=NULL,*font=NULL;
    for(unsigned i=0;i<entry_count;++i){
        const Entry *entry=&entries[i];
        int32_t seconds=-1;
        bool pending=false;
        for(uint32_t j=0;j<entry->count;++j)
            pending|=live_source(server,&sources[entry->first+j],now,&seconds);
        if(!pending)continue;
        if(!list){
            uintptr_t shared=0;
            list=viewport_draw_list((void *)viewport,0,"##ReinforcementMap");
            if(!list)break;
            if(read_memory((uintptr_t)list+0x38,&shared,sizeof shared)&&shared)
                read_memory(shared+8,&font,sizeof font);
        }
        draw_map_marker(list,font,client,&view,&projection,entry,seconds);
    }
    return DK2ML_CALL_ORIGINAL;
}

static void *resolve_marker_render(const DK2ML_API *loader){
    void *render=loader->ResolveSymbol("ImGui::Render");
    viewport_draw_list=(void *)loader->ResolveSymbol("GetViewportDrawList");
    draw_polyline=(void *)loader->ResolveSymbol("ImDrawList::AddPolyline");
    draw_line=(void *)loader->ResolveSymbol("ImDrawList::AddLine");
    draw_text=(void *)loader->ResolveSymbol("ImFont::RenderText");
    game_menu_open=(void *)loader->ResolveSymbol("GameGUI::IsAnyMenuOpened");
    project_point=(void *)loader->ResolveSymbol("GameClient::ConvertMapToScreenCoords");
    if((uintptr_t)render!=image+0x2d5bc0||(uintptr_t)viewport_draw_list!=image+0x2d1cc0||
       (uintptr_t)draw_polyline!=image+0x2edcd0||(uintptr_t)draw_line!=image+0x2efee0||
       (uintptr_t)draw_text!=image+0x2f49d0||(uintptr_t)game_menu_open!=image+0xfb320||(uintptr_t)project_point!=image+0x184d70)
        return NULL;
    return render;
}

static bool install_marker_render(const DK2ML_API *loader,void *render){
    return loader->CreateSafeHook(render,marker_render_pre,NULL,NULL)==DK2ML_OK &&
           loader->EnableHook(render)==DK2ML_OK;
}
