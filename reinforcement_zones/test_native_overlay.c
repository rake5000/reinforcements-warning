#undef NDEBUG
#define R5K_GAMEPLAY_NATIVE
#include <assert.h>
#include <io.h>
#include "overlay.c"
_Static_assert(sizeof(Entry)==24,"scanner entry protocol");
_Static_assert(sizeof(Source)==20,"native source layout");
static wchar_t test_directory[MAX_PATH];
static unsigned subscriptions,published,options_added,hooks_created,hooks_enabled;
static unsigned mock_game_version=112;
static bool mock_114_b;
static uintptr_t mock_image;
static bool missing_render_symbol,bad_render_symbol,bad_field,bad_spawner_layout,missing_spawner_symbol;
static DK2ML_Option enabled_option;
static void mock_log(const char *fmt,...){(void)fmt;}
static const wchar_t *mock_config(void){return test_directory;}
static void *mock_resolve(const char *name){
    if(mock_game_version==113||mock_game_version==114||mock_game_version==116){
        const bool v116=mock_game_version==116;
        if((mock_114_b||v116)&&!strcmp(name,"Spawner_Server::GetType"))
            return missing_spawner_symbol?NULL:(void*)(mock_image+(v116?0x305fc0:0x2c81c0));
        if((mock_114_b||v116)&&!strcmp(name,"g_pObjectLibrary"))return (void*)(mock_image+(v116?0x11105f0:0x103b458));
        const bool newer=mock_game_version==114;
        static const struct {const char *name;unsigned r113,r114,r114b,r115;} symbols[]={
            {"GameClient::UpdateCamera",0x1920e0,0x1924d0,0x187f60,0x1a67e0},
            {"g_pGameClient",0x105d3f0,0x105d400,0x1039c60,0x110ede0},{"g_pGameServer",0x105f398,0x105f3b8,0x103bc18,0x1110df8},
            {"g_pGameGUI",0x10315c8,0x10315d8,0x100de38,0x10e2fa8},{"GImGui",0x105f3e0,0x105f400,0x103bc60,0x1110e08},
            {"Trigger_Server::GetType",0x2e0c40,0x2e13f0,0x2c9070,0x306d50},
            {"Waypoints_Server::GetType",0x2e38e0,0x2e4090,0x2cbd70,0x309ce0},
            {"Human_Template::GetType",0x201df0,0x2025c0,0x1f43c0,0x21a1b0},
            {"ImGui::Render",0x2ff800,0x2fffb0,0x2e7530,0x327e00},{"GetViewportDrawList",0x2fc350,0x2fcb00,0x2e3810,0x323fc0},
            {"ImDrawList::AddPolyline",0x316480,0x316c30,0x2ffb60,0x3414f0},{"ImDrawList::AddLine",0x318080,0x318830,0x301bd0,0x342fc0},
            {"GameGUI::IsAnyMenuOpened",0x109080,0x1095b0,0xfad40,0x10e7e0},
            {"ImFont::CalcTextSizeA",0x31f1a0,0x31f950,0x306070,0x347fe0},{"ImFont::RenderChar",0x31f550,0x31fd00,0x3062e0,0x3483c0}
        };
        if(missing_render_symbol&&!strcmp(name,"ImFont::RenderChar"))return NULL;
        for(unsigned i=0;i<sizeof symbols/sizeof symbols[0];++i)
            if(!strcmp(name,symbols[i].name))return (void*)(mock_image+(v116?symbols[i].r115:newer?(mock_114_b?symbols[i].r114b:symbols[i].r114):symbols[i].r113)+(bad_render_symbol&&!strcmp(name,"ImFont::RenderChar")?1:0));
        return NULL;
    }
    if(!strcmp(name,"GameClient::UpdateCamera"))return (void*)(uintptr_t)0x1187f70;
    if(!strcmp(name,"GameClient::ConvertMapToScreenCoords"))return (void*)(uintptr_t)0x1184d70;
    if(!strcmp(name,"Trigger_Server::GetType"))return (void*)(uintptr_t)0x12b91c0;
    if(!strcmp(name,"Waypoints_Server::GetType"))return (void*)(uintptr_t)0x12bb9f0;
    if(!strcmp(name,"Human_Template::GetType"))return (void*)(uintptr_t)0x11ee8a0;
    if(!strcmp(name,"ImGui::Render"))return (void*)(uintptr_t)0x12d5bc0;
    if(!strcmp(name,"GetViewportDrawList"))return (void*)(uintptr_t)0x12d1cc0;
    if(!strcmp(name,"ImDrawList::AddPolyline"))return (void*)(uintptr_t)0x12edcd0;
    if(!strcmp(name,"ImDrawList::AddLine"))return (void*)(uintptr_t)0x12efee0;
    if(!strcmp(name,"ImFont::RenderText"))return missing_render_symbol?NULL:(void*)(uintptr_t)0x12f49d0;
    if(!strcmp(name,"GameGUI::IsAnyMenuOpened"))return (void*)(uintptr_t)0x10fb320;
    return NULL;
}
static uint32_t mock_version(void){return mock_game_version;}
static int mock_field(const char *type,const char *name){
    if(mock_game_version==112)return 0x7e208;
    if(!strcmp(type,"Spawner_Server")&&!strcmp(name,"m_spawnEntityTemplate"))return bad_spawner_layout?313:312;
    for(unsigned i=0;i<sizeof modern_fields/sizeof modern_fields[0];++i)
        if(!strcmp(type,modern_fields[i].type)&&!strcmp(name,modern_fields[i].field))
            return modern_fields[i].offset+(bad_field?1:0);
    return -1;
}
static uint32_t mock_type_size(const char *type){
    if(!strcmp(type,"GameCommon"))return 516616;
    if(!strcmp(type,"GameServer"))return 639176;
    if(!strcmp(type,"Entity_Server"))return 280;
    if(!strcmp(type,"Trigger_Server"))return 520;
    if(!strcmp(type,"Waypoints_Server"))return 400;
    if(!strcmp(type,"ImGuiContext"))return 25048;
    if(!strcmp(type,"Spawner_Server"))return 328;
    return 0;
}
static DK2ML_Status mock_add(const DK2ML_Option *option){options_added++;if(option->value==&overlay_enabled)enabled_option=*option;return DK2ML_OK;}
static DK2ML_Status mock_publish(const char *name,uint32_t version,const void *interface){
    assert(!strcmp(name,"Rake5000.Settings.ReinforcementOverlay")&&version==1&&interface==&overlay_settings);published++;return DK2ML_OK;
}
static DK2ML_Status mock_subscribe(DK2ML_EventType type,DK2ML_EventFn callback,void *user){
    (void)user;assert(callback&&(type==DK2ML_EVENT_FRAME||type==DK2ML_EVENT_MAP_LOADED));subscriptions++;return DK2ML_OK;
}
static unsigned polylines,lines,labels;
static unsigned projections;
static float *mock_project(void *client,float *out,const float *world){
    (void)client;++projections;out[0]=world[0];out[1]=world[2];return out;
}
static void mock_polyline(void *list,const MarkerVec2 *points,int count,uint32_t color,int flags,float width){
    assert(list&&points&&count==4&&color&&flags==1&&width>0);
    assert(points[0].x==50&&points[0].y==39);
    ++polylines;
}
static void mock_line(void *list,const MarkerVec2 *a,const MarkerVec2 *b,uint32_t color,float width){
    assert(list&&a->x==b->x&&a->y<b->y&&color&&width>0);++lines;
}
static void mock_text(void *font,void *list,float size,MarkerVec2 pos,uint32_t color,const float *clip,
                      const char *begin,const char *end,float wrap,bool fine){
    assert(font&&list&&size==15&&isfinite(pos.x)&&color&&clip[2]==100&&
           end-begin==2&&!strcmp(begin,"9s")&&wrap==0&&!fine);++labels;
}
static DK2ML_Status mock_hook(void *target,DK2ML_PreFn pre,DK2ML_PostFn post,void *user){
    unsigned rva=mock_game_version==116?0x327e00:mock_game_version==114?(mock_114_b?0x2e7530:0x2fffb0):mock_game_version==113?0x2ff800:0x2d5bc0;
    assert(target==(void*)(image+rva)&&pre==marker_render_pre&&!post&&!user);++hooks_created;return DK2ML_OK;
}
static DK2ML_Status mock_enable(void *target){
    unsigned rva=mock_game_version==116?0x327e00:mock_game_version==114?(mock_114_b?0x2e7530:0x2fffb0):mock_game_version==113?0x2ff800:0x2d5bc0;
    assert(target==(void*)(image+rva));++hooks_enabled;return DK2ML_OK;
}
static bool simulate_menu_open;
static bool mock_menu_open(void *gui){assert(gui==(void*)1);return simulate_menu_open;}
static void test_menu(void){
    uintptr_t saved_image=image,saved_gui_slot=gui_slot;
    unsigned char *fixture=calloc(1,0xfe71a8+sizeof(uintptr_t));assert(fixture);
    image=(uintptr_t)fixture;gui_slot=image+0xfe71a8;game_menu_open=mock_menu_open;
    assert(marker_menu_blocks_render());
    uintptr_t gui=1;memcpy(fixture+0xfe71a8,&gui,sizeof gui);
    assert(!marker_menu_blocks_render());
    simulate_menu_open=true;assert(marker_menu_blocks_render());
    free(fixture);image=saved_image;gui_slot=saved_gui_slot;
}
static void test_113_projection(void){
    const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    const MarkerProjection projection={10,20,200,100};
    const MarkerViewport viewport={{4,6},{240,160}};
    unsigned char *client=calloc(1,0x107294+180+sizeof identity);
    assert(client);
    memcpy(client+0x107294+48,identity,sizeof identity);
    memcpy(client+0x107294+180,identity,sizeof identity);
    const float world[3]={0.5f,0.5f,0};
    MarkerVec2 screen;
    modern_profile=&profile_113;
    assert(marker_screen((uintptr_t)client,&viewport,&projection,world,&screen));
    assert(screen.x==164&&screen.y==71);
    modern_profile=&profile_114;
    assert(marker_screen((uintptr_t)client,&viewport,&projection,world,&screen));
    assert(screen.x==164&&screen.y==71);
    modern_profile=&profile_114_b;
    assert(marker_screen((uintptr_t)client,&viewport,&projection,world,&screen));
    assert(screen.x==164&&screen.y==71);
    modern_profile=&profile_116;
    assert(marker_screen((uintptr_t)client,&viewport,&projection,world,&screen));
    assert(screen.x==164&&screen.y==71);
    const float zero=0;
    memcpy(client+0x107294+180+15*4,&zero,sizeof zero);
    assert(!marker_screen((uintptr_t)client,&viewport,&projection,world,&screen));
    modern_profile=NULL;
    free(client);
}

typedef struct {
    MarkerDrawVert vertices[12],*vtx;
    uint16_t indices[30],*idx;
    unsigned current,pushed,popped,reserved;
} MarkerMockList;
static void mock_push_texture(void *list,void *texture){
    MarkerMockList *m=list;
    assert(texture==(void *)(uintptr_t)(m->pushed?19:17));
    ++m->pushed;
}
static void mock_pop_texture(void *list){++((MarkerMockList *)list)->popped;}
static void mock_reserve_mesh(void *list,int idx_count,int vtx_count){
    MarkerMockList *m=list;
    assert(idx_count==(m->reserved?24:6)&&vtx_count==(m->reserved?8:4));
    ++m->reserved;
}
static void test_marker_rotation(void){
    // Use the actual modern matrix projection and a perspective camera.
    // Rotating the view around a centered marker must leave its screen
    // orientation, size, UVs and label placement unchanged.
    const MarkerViewport viewport={{0,0},{200,100}};
    const MarkerProjection projection={0,0,200,100};
    const Entry entry={{0,0,0},0,0,0};
    const float lens[16]={1.4f,0,0,0,0,1.4f,0,0,0,0,-1,-1,0,0,-1,0};
    unsigned char *client=calloc(1,0x107294+180+sizeof lens);
    assert(client);
    memcpy(client+0x107294+180,lens,sizeof lens);
    modern_profile=&profile_116;
    const float angles[]={0,0.7853981634f,1.5707963268f,3.1415926536f,4.7123889804f};
    const float tilts[]={0,0.65f};
    for(unsigned p=0;p<sizeof tilts/sizeof tilts[0];++p){
        MarkerDrawVert reference[12];
        MarkerVec2 reference_center={0};
        float reference_label=0;
        const float a=cosf(tilts[p]),b=sinf(tilts[p]);
        for(unsigned j=0;j<sizeof angles/sizeof angles[0];++j){
            const float c=cosf(angles[j]),s=sinf(angles[j]);
            const float matrix[16]={c,0,-s,0,s*a,b,c*a,0,s*b,-a,c*b,-10,0,0,0,1};
            memcpy(client+0x107294+48,matrix,sizeof matrix);
            MarkerMockList mesh={0};mesh.vtx=mesh.vertices;mesh.idx=mesh.indices;
            MarkerVec2 center;float label;
            assert(draw_native_marker(&mesh,(uintptr_t)client,&viewport,&projection,&entry,&center,&label)==MARKER_NATIVE_DRAWN);
            assert(mesh.current==12&&mesh.pushed==2&&mesh.popped==2);
            assert(mesh.vertices[0].pos.x<mesh.vertices[2].pos.x);
            assert(mesh.vertices[1].pos.y<mesh.vertices[3].pos.y);
            if(!j){
                memcpy(reference,mesh.vertices,sizeof reference);
                reference_center=center;reference_label=label;
            }else{
                assert(fabsf(center.x-reference_center.x)<.001f&&fabsf(center.y-reference_center.y)<.001f);
                assert(fabsf(label-reference_label)<.001f);
                for(unsigned i=0;i<12;++i){
                    assert(fabsf(mesh.vertices[i].pos.x-reference[i].pos.x)<.001f);
                    assert(fabsf(mesh.vertices[i].pos.y-reference[i].pos.y)<.001f);
                    assert(mesh.vertices[i].uv.x==reference[i].uv.x&&mesh.vertices[i].uv.y==reference[i].uv.y);
                    assert(mesh.vertices[i].color==reference[i].color);
                }
            }
        }
    }
    modern_profile=NULL;
    free(client);
}
static void test_render(void){
    marker_mesh_ready=false;
    project_point=mock_project;draw_polyline=mock_polyline;draw_line=mock_line;draw_text=mock_text;
    const MarkerViewport view={{0,0},{100,100}};
    const MarkerProjection projection={0,0,100,100};
    Entry entry={{50,0,50},0,0,0};
    MarkerWave timed={0};consider_wave(&timed,(LiveWave){.remaining_ms=9000});
    draw_map_marker((void*)1,(void*)1,0,&view,&projection,&entry,&timed);
    assert(polylines==2&&lines==2&&labels==2);
    entry.radius=2;
    show_countdown=false;
    draw_map_marker((void*)1,(void*)1,0,&view,&projection,&entry,&timed);
    assert(polylines==4&&lines==4&&labels==2&&projections==2);
    entry.position[0]=200;
    draw_map_marker((void*)1,(void*)1,0,&view,&projection,&entry,&timed);
    entry.position[2]=NAN;
    draw_map_marker((void*)1,(void*)1,0,&view,&projection,&entry,&timed);
    assert(polylines==4&&labels==2);
    show_countdown=true;
    entry.position[0]=entry.position[2]=50;
    MarkerMockList mesh={0};mesh.vtx=mesh.vertices;mesh.idx=mesh.indices;
    marker_mesh_ready=true;marker_reserve=mock_reserve_mesh;
    marker_push_texture=mock_push_texture;marker_pop_texture=mock_pop_texture;
    marker_vtx_write=offsetof(MarkerMockList,vtx);marker_idx_write=offsetof(MarkerMockList,idx);
    marker_vtx_current=offsetof(MarkerMockList,current);
    marker_icon=(MarkerTexture){17,{0,0},{1,1}};
    marker_outline=(MarkerTexture){19,{.2f,.3f},{.8f,.9f}};
    draw_map_marker(&mesh,(void*)1,0,&view,&projection,&entry,&timed);
    assert(mesh.pushed==2&&mesh.popped==2&&mesh.reserved==2);
    assert(mesh.current==12&&mesh.vtx==mesh.vertices+12&&mesh.idx==mesh.indices+30);
    assert(polylines==4&&lines==4&&labels==4);
    assert(mesh.vertices[0].pos.x==49.5f&&mesh.vertices[0].uv.x==token_mesh[0].u);
    assert(mesh.vertices[4].color==0xaf0079f7&&mesh.vertices[0].color==0xffffffff);
    assert(fabsf(mesh.vertices[4].uv.x-(.2f+.6f*outline_mesh[0].u))<.00001f);
    for(unsigned i=0;i<6;++i)assert(mesh.indices[i]==token_indices[i]);
    for(unsigned i=0;i<24;++i)assert(mesh.indices[6+i]==4+outline_indices[i]);
    test_marker_rotation();
    marker_icon.gl_name=marker_outline.gl_name=0;marker_mesh_ready=false;
}
static void put_ptr(unsigned char *object,unsigned offset,const void *value){memcpy(object+offset,&value,sizeof value);}
static void test_discovery(void){
    static unsigned char server[0x2e8+8*SERVER_ENTITY_LIMIT];
    unsigned char trigger[3][0x220]={0},route[3][0x190]={0},human[0x108]={0},referrer[0x68]={0};
    uintptr_t tv[]={0,image+0x2b91c0},wv[]={0,image+0x2bb9f0},hv[]={image+0x1ee8a0,0};
    uint32_t links[]={10,11,12},incoming=2;
    float points[][3]={{1,0.1f,2},{2,0.1f,2},{9,0.1f,8}};
    float details[][3]={{0,1,1.2f},{0,1,1.2f},{0,1,2}};
    put_ptr(server,0x28,server);
    put_ptr(human,0,hv);human[0x100]=1;
    put_ptr(referrer,0x58,&incoming);referrer[0x60]=1;
    put_ptr(server,0x2e8+8*5,referrer);
    for(unsigned i=0;i<3;i++){
        trigger[i][0x10]=(unsigned char)(i+1);
        put_ptr(trigger[i],0,tv);put_ptr(trigger[i],0x58,&links[i]);trigger[i][0x60]=1;
        put_ptr(trigger[i],0x120,human);trigger[i][0x150]=3;
        put_ptr(server,0x2e8+8*(i+1),trigger[i]);
        put_ptr(route[i],0,wv);put_ptr(route[i],0x168,points[i]);route[i][0x170]=1;
        put_ptr(route[i],0x180,details[i]);route[i][0x188]=1;
        put_ptr(server,0x2e8+8*links[i],route[i]);
    }
    unsigned unresolved=0;
    assert(discover_reinforcements((uintptr_t)server,&unresolved)&&!unresolved);
    assert(entry_count==2&&entries[0].count==2&&entries[0].radius==0&&entries[0].position[1]==0);
    assert(sources[0].id==1&&!sources[0].referenced&&sources[1].id==2&&sources[1].referenced);
    assert(entries[1].first==2&&entries[1].count==1&&entries[1].radius==2);
    assert(discovery_hostile_count((uintptr_t)trigger[0])==3);
    trigger[1][0x150]=5;
    LiveWave slow={.trigger=(uintptr_t)trigger[0],.remaining_ms=4900,.repeat_ms=16000,.flags=1,.enabled=true};
    LiveWave fast={.trigger=(uintptr_t)trigger[1],.remaining_ms=4100,.repeat_ms=6000,.flags=4,.enabled=true};
    MarkerWave marker={0};char first[64],second[64];
    consider_wave(&marker,slow);consider_wave(&marker,fast);
    format_marker_labels(&marker,first,second);
    assert(!strcmp(first,"5s \xc2\xb7 5 enemies"));
    show_repeat=false;
    show_repeat=true;show_countdown=false;
    format_marker_labels(&marker,first,second);
    assert(!strcmp(first,"5 enemies")&&!strcmp(second,"Repeats every 6s"));
    show_wave_size=false;
    format_marker_labels(&marker,first,second);
    assert(!*first&&!strcmp(second,"Repeats every 6s"));
    show_countdown=show_wave_size=true;show_repeat=false;
    slow.remaining_ms=fast.remaining_ms=-1;marker=(MarkerWave){0};
    consider_wave(&marker,slow);consider_wave(&marker,fast);
    format_marker_labels(&marker,first,second);
    assert(!strcmp(first,"Multiple triggers"));
    slow.enabled=false;slow.referenced=true;slow.flags=8;marker=(MarkerWave){0};
    consider_wave(&marker,slow);format_marker_labels(&marker,first,second);
    assert(!strcmp(first,"On signal \xc2\xb7 3 enemies"));
    show_trigger_labels=false;format_marker_labels(&marker,first,second);
    assert(!strcmp(first,"3 enemies"));
    show_wave_size=false;format_marker_labels(&marker,first,second);assert(!*first);
    show_trigger_labels=show_wave_size=true;
    const uint32_t high=10000;
    put_ptr(server,0x2e8+8*high,route[2]);
    links[2]=high;
    unsigned saved_capacity=entity_capacity;
    unresolved=0;
    assert(discover_reinforcements((uintptr_t)server,&unresolved)&&unresolved==1&&entry_count==1);
    entity_capacity=12000;unresolved=0;
    assert(discover_reinforcements((uintptr_t)server,&unresolved)&&!unresolved&&entry_count==2);
    put_ptr(server,0x2e8+8*3,NULL);
    put_ptr(server,0x2e8+8*11998,trigger[2]);
    put_ptr(server,0x2e8+8*11999,route[2]);
    links[2]=11999;unresolved=0;
    assert(discover_reinforcements((uintptr_t)server,&unresolved)&&!unresolved&&entry_count==2&&sources[2].id==11998);
    entity_capacity=SERVER_ENTITY_LIMIT+1;
    assert(!discover_reinforcements((uintptr_t)server,&unresolved));
    put_ptr(server,0x2e8+8*11998,NULL);put_ptr(server,0x2e8+8*3,trigger[2]);
    entity_capacity=saved_capacity;
    links[2]=SERVER_ENTITY_LIMIT;
    assert(discover_reinforcements((uintptr_t)server,&unresolved)&&unresolved==1&&entry_count==1);
    human[0x100]=0;unresolved=0;
    assert(discover_reinforcements((uintptr_t)server,&unresolved)&&!unresolved&&!entry_count);
}
static void put_int(unsigned char *object,unsigned offset,int value){memcpy(object+offset,&value,4);}
static void test_spawner_discovery(void){
    static unsigned char server[0x2e8+8*SERVER_ENTITY_LIMIT];
    unsigned char trigger[3][0x220]={0},spawn[4][0x148]={0},route[0x190]={0};
    unsigned char human[0x108]={0},friendly[0x108]={0},library[0x38]={0};
    unsigned char nodes[2][0x20]={0},sentinel[0x20]={0};
    uintptr_t tv[]={0,trigger_type},sv[]={0,0x12345678},wv[]={0,waypoints_type};
    uintptr_t hv[]={human_template_type,0},buckets[2]={(uintptr_t)nodes[0],(uintptr_t)nodes[1]};
    uintptr_t library_pointer=(uintptr_t)library;
    spawner_type=sv[1];object_library_slot=(uintptr_t)&library_pointer;
    put_ptr(library,0x08,sentinel);put_ptr(library,0x18,buckets);
    put_ptr(nodes[1],0x08,nodes[0]);put_int(nodes[0],0x10,9323540);
    put_int(nodes[1],0x10,1654279292);put_ptr(nodes[0],0x18,human);put_ptr(nodes[1],0x18,friendly);
    put_ptr(human,0,hv);human[0x100]=1;put_ptr(friendly,0,hv);
    assert(discovery_template_by_hash(9323540)==(uintptr_t)human);
    assert(discovery_template_by_hash(1654279292)==(uintptr_t)friendly);
    assert(!discovery_template_by_hash(42));
    put_ptr(server,0x28,server);
    const uint32_t links[3][3]={{10,11,14},{12,0,0},{13,0,0}};
    float positions[4][3]={{12.588f,0,-9.158f},{15.178f,0,-9.018f},{13.612f,0,-9.181f},{5,0,5}};
    for(unsigned j=0;j<4;++j){
        put_ptr(spawn[j],0,sv);memcpy(spawn[j]+0x6c,positions[j],sizeof positions[j]);
        put_int(spawn[j],0x138,j==3?42:j==2?1654279292:9323540);
        put_ptr(server,0x2e8+8*(10+j),spawn[j]);
    }
    float point[3]={1,0,1},detail[3]={0,1,1.2f};
    put_ptr(route,0,wv);put_ptr(route,0x168,point);route[0x170]=1;
    put_ptr(route,0x180,detail);route[0x188]=1;put_ptr(server,0x2e8+8*14,route);
    for(unsigned j=0;j<3;++j){
        put_ptr(trigger[j],0,tv);put_ptr(trigger[j],0x58,links[j]);trigger[j][0x60]=j==0?3:1;
        put_int(trigger[j],0x10,j+1);put_ptr(server,0x2e8+8*(j+1),trigger[j]);
    }
    unsigned unresolved=0;
    assert(discover_reinforcements((uintptr_t)server,&unresolved)&&!unresolved);
    assert(entry_count==2&&sources[0].spawner_count==2&&sources[1].spawner_count==2);
    friendly[0x100]=1;unresolved=0;
    assert(discover_reinforcements((uintptr_t)server,&unresolved)&&!unresolved);
    assert(entry_count==2&&entries[0].count==2&&sources[1].id==2&&sources[1].spawner_count==1);
    put_ptr(trigger[0],0x120,human);trigger[0][0x150]=3;
    assert(discover_reinforcements((uintptr_t)server,&unresolved)&&!unresolved&&entry_count==3);
    LiveWave wave={.trigger=(uintptr_t)trigger[0],.remaining_ms=60000,.repeat_ms=20000,
        .flags=1,.enabled=true,.spawner_count=2};
    MarkerWave marker={0};char first[64],second[64];
    consider_wave(&marker,wave);show_repeat=true;format_marker_labels(&marker,first,second);
    assert(!strcmp(first,"60s \xc2\xb7 5 enemies")&&!strcmp(second,"Rearm delay: 20s"));
    show_repeat=false;
    Source source={1,0,0,0,2};
    trigger[0][0x18c]=1;trigger[0][0x200]=1;put_int(trigger[0],0x174,20000);
    put_int(trigger[0],0x1bc,90000);put_int(trigger[0],0x204,1);
    assert(read_live_wave((uintptr_t)server,&source,70000,&wave)&&wave.remaining_ms==-1);
    trigger[0][0x200]=0;put_int(trigger[0],0x1b8,150000);
    assert(read_live_wave((uintptr_t)server,&source,90000,&wave)&&wave.remaining_ms==60000);
    spawner_type=object_library_slot=0;
}
static void reset_registration_counts(void){
    subscriptions=published=options_added=hooks_created=hooks_enabled=0;
}
static void assert_no_registration(void){
    assert(!subscriptions&&!published&&!options_added&&!hooks_created&&!hooks_enabled);
}
static void test_modern_bindings(DK2ML_API *loader){
    unsigned char *fixture=calloc(1,4096);assert(fixture);
    mock_image=(uintptr_t)fixture;
    IMAGE_DOS_HEADER dos={0};dos.e_magic=IMAGE_DOS_SIGNATURE;dos.e_lfanew=0x100;
    memcpy(fixture,&dos,sizeof dos);
    IMAGE_NT_HEADERS64 nt={0};nt.Signature=IMAGE_NT_SIGNATURE;
    nt.FileHeader.Machine=IMAGE_FILE_MACHINE_AMD64;nt.OptionalHeader.Magic=IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    for(unsigned build=0;build<4;++build){
        unsigned version=build==0?113:build==3?116:114;
        mock_game_version=version;
        mock_114_b=build==2;
        nt.OptionalHeader.SizeOfImage=version==116?0x1586000:mock_114_b?0x14a5000:0x14c6000;
        nt.FileHeader.TimeDateStamp=0;
        memcpy(fixture+0x100,&nt,sizeof nt);
        assert(gameplay_overlay_init(loader,NULL)!=0);assert_no_registration();
        nt.FileHeader.TimeDateStamp=version==116?0x6b2bada8:version==113?0x6b0b39d0:mock_114_b?0x6b0fe9fc:0x6b0f18c3;
        memcpy(fixture+0x100,&nt,sizeof nt);
        /* Correct version and camera symbol are not sufficient: wrong image size
         * must fail before options, subscriptions or hooks are installed. */
        nt.OptionalHeader.SizeOfImage^=0x1000;
        memcpy(fixture+0x100,&nt,sizeof nt);
        assert(gameplay_overlay_init(loader,NULL)!=0);assert_no_registration();
        nt.OptionalHeader.SizeOfImage^=0x1000;
        memcpy(fixture+0x100,&nt,sizeof nt);
        bad_field=true;assert(gameplay_overlay_init(loader,NULL)!=0);assert_no_registration();bad_field=false;
        missing_render_symbol=true;assert(gameplay_overlay_init(loader,NULL)!=0);assert_no_registration();missing_render_symbol=false;
        bad_render_symbol=true;assert(gameplay_overlay_init(loader,NULL)!=0);assert_no_registration();bad_render_symbol=false;
        assert(gameplay_overlay_init(loader,NULL)==0);
        assert(modern_profile==(build==0?&profile_113:build==1?&profile_114:build==2?&profile_114_b:&profile_116));
        assert(entity_capacity==12000&&subscriptions==1&&published==1&&options_added==6&&hooks_created==1&&hooks_enabled==1);
        if(build==3){
            assert(spawner_type==mock_image+0x305fc0&&object_library_slot==mock_image+0x11105f0);
            reset_registration_counts();
            missing_spawner_symbol=true;
            assert(gameplay_overlay_init(loader,NULL)==0);
            assert(!spawner_type&&!object_library_slot&&hooks_enabled==1);
            missing_spawner_symbol=false;
            reset_registration_counts();
            bad_spawner_layout=true;
            assert(gameplay_overlay_init(loader,NULL)==0);
            assert(!spawner_type&&!object_library_slot&&hooks_enabled==1);
            bad_spawner_layout=false;
        }else if(build==2){
            assert(spawner_type==mock_image+0x2c81c0&&object_library_slot==mock_image+0x103b458);
        }else assert(!spawner_type&&!object_library_slot);
        reset_registration_counts();
    }
    mock_114_b=false;mock_game_version=117;assert(gameplay_overlay_init(loader,NULL)!=0);assert_no_registration();
    loader->GetGameVersion=NULL;assert(gameplay_overlay_init(loader,NULL)!=0);assert_no_registration();
    loader->GetGameVersion=mock_version;mock_game_version=112;
    missing_render_symbol=true;assert(gameplay_overlay_init(loader,NULL)!=0);assert_no_registration();missing_render_symbol=false;
    free(fixture);
}
int main(void){
    wchar_t temp[MAX_PATH],unique[MAX_PATH];assert(GetTempPathW(MAX_PATH,temp));assert(GetTempFileNameW(temp,L"r5o",0,unique));assert(DeleteFileW(unique));assert(CreateDirectoryW(unique,NULL));
    swprintf(test_directory,MAX_PATH,L"%ls\\",unique);
    DK2ML_API loader={0};loader.apiVersion=3;loader.GetGameVersion=mock_version;loader.ResolveSymbol=mock_resolve;loader.GetFieldOffset=mock_field;loader.GetConfigDir=mock_config;
    loader.Log=mock_log;loader.AddOption=mock_add;loader.PublishInterface=mock_publish;loader.Subscribe=mock_subscribe;loader.CreateSafeHook=mock_hook;loader.EnableHook=mock_enable;
    loader.GetTypeSize=mock_type_size;
    test_modern_bindings(&loader);
    assert(gameplay_overlay_init(&loader,NULL)==0);assert(subscriptions==1&&published==1&&options_added==6&&overlay_enabled&&show_countdown&&show_wave_size&&show_repeat&&show_trigger_labels);
    *(bool*)enabled_option.value=false;enabled_option.onChange(&enabled_option,NULL);
    assert(!overlay_enabled&&GetPrivateProfileIntW(L"Overlay",L"Enabled",9,overlay_config)==0);
    *(bool*)enabled_option.value=true;enabled_option.onChange(&enabled_option,NULL);
    assert(GetPrivateProfileIntW(L"Overlay",L"Enabled",9,overlay_config)==1);
    Source source={1,7,9,0,0};
    current_map=1;
    scan_started=true;entry_count=1;overlay_map_loaded(NULL,NULL);
    assert(!scan_started&&!entry_count&&!current_map);
    // Real live_source logic on a small in-process fixture; no game functions run.
    unsigned char server[0x400]={0},object[0x220]={0};uintptr_t vtable[2]={0,image+0x2b91c0};uintptr_t object_pointer=(uintptr_t)object;
    memcpy(server+0x2e8+8,&object_pointer,8);uintptr_t vt=(uintptr_t)vtable;memcpy(object,&vt,8);
    put_int(object,0x10,1);float position[]={7,0,9};memcpy(object+0x6c,position,sizeof position);
    put_int(object,0x174,-1);put_int(object,0x178,1);put_int(object,0x1b8,8500);put_int(object,0x204,1);
    object[0x18c]=1;LiveWave wave;assert(read_live_wave((uintptr_t)server,&source,7000,&wave)&&wave.remaining_ms==1500);
    object[0x18c]=0;object[0x200]=1;assert(!read_live_wave((uintptr_t)server,&source,9000,&wave));
    source.referenced=1;assert(read_live_wave((uintptr_t)server,&source,9000,&wave));source.referenced=0;
    object[0x18c]=1;put_int(object,0x174,3000);put_int(object,0x1bc,11500);
    assert(read_live_wave((uintptr_t)server,&source,9000,&wave)&&wave.remaining_ms==2500);
    put_int(object,0x1bc,-1);
    assert(read_live_wave((uintptr_t)server,&source,9000,&wave)&&wave.remaining_ms==-1);
    vtable[1]=0;assert(read_live_wave((uintptr_t)server,&source,9000,&wave));
    show_countdown=show_wave_size=false;show_repeat=true;overlay_changed(NULL,NULL);
    assert(GetPrivateProfileIntW(L"Overlay",L"ShowCountdown",9,overlay_config)==0);
    assert(GetPrivateProfileIntW(L"Overlay",L"ShowWaveSize",9,overlay_config)==0);
    assert(GetPrivateProfileIntW(L"Overlay",L"ShowRepeat",9,overlay_config)==1);
    reset_module_settings();
    assert(show_countdown&&show_wave_size&&show_repeat&&show_trigger_labels);
    test_discovery();
    test_spawner_discovery();
    test_render();
    test_113_projection();
    test_menu();
    gameplay_overlay_shutdown();assert(DeleteFileW(overlay_config));assert(RemoveDirectoryW(unique));
    puts("PASS: in-game render submission, Escape-menu visibility, one projection per icon, countdown text, shared-wave details, option persistence and clipping, native discovery, grouped markers, rings, reverse links, registration/settings, same-map reset, first-wave and repeat countdown/completion and conservative unknown-source handling.");
    return 0;
}
