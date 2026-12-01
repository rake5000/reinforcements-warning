#undef NDEBUG
#define R5K_GAMEPLAY_NATIVE
#include <assert.h>
#include <io.h>
#include "overlay.c"
_Static_assert(sizeof(Entry)==24,"scanner entry protocol");
_Static_assert(sizeof(Source)==16,"scanner source protocol");
static wchar_t test_directory[MAX_PATH];
static unsigned subscriptions,published,options_added,hooks_created,hooks_enabled;
static bool missing_render_symbol;
static uint32_t mock_version=112;
static uint32_t mock_game_version(void){return mock_version;}
static DK2ML_Option enabled_option;
static void mock_log(const char *fmt,...){(void)fmt;}
static const wchar_t *mock_config(void){return test_directory;}
static void *mock_resolve(const char *name){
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
static int mock_field(const char *type,const char *name){(void)type;(void)name;return 0x7e208;}
static DK2ML_Status mock_add(const DK2ML_Option *option){options_added++;if(option->type==DK2ML_OPTION_BOOL)enabled_option=*option;return DK2ML_OK;}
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
    assert(target==(void*)(image+0x2d5bc0)&&pre==marker_render_pre&&!post&&!user);++hooks_created;return DK2ML_OK;
}
static DK2ML_Status mock_enable(void *target){
    assert(target==(void*)(image+0x2d5bc0));++hooks_enabled;return DK2ML_OK;
}
static bool simulate_menu_open;
static bool mock_menu_open(void *gui){assert(gui==(void*)1);return simulate_menu_open;}
static void test_menu(void){
    uintptr_t saved_image=image;
    unsigned char *fixture=calloc(1,0xfe71a8+sizeof(uintptr_t));assert(fixture);
    image=(uintptr_t)fixture;game_menu_open=mock_menu_open;
    assert(marker_menu_blocks_render());
    uintptr_t gui=1;memcpy(fixture+0xfe71a8,&gui,sizeof gui);
    assert(!marker_menu_blocks_render());
    simulate_menu_open=true;assert(marker_menu_blocks_render());
    free(fixture);image=saved_image;
}
static void test_world_projection(void){
    const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    const MarkerProjection viewport={10,20,100,200};
    const float center[3]={0,0,0},upper_right[3]={1,1,0},invalid[3]={NAN,0,0};
    MarkerVec2 out;
    assert(marker_project_world(center,identity,identity,&viewport,&out)&&out.x==60&&out.y==120);
    assert(marker_project_world(upper_right,identity,identity,&viewport,&out)&&out.x==110&&out.y==220);
    assert(!marker_project_world(invalid,identity,identity,&viewport,&out));
    float behind[16];memcpy(behind,identity,sizeof behind);behind[15]=-1;
    assert(!marker_project_world(center,identity,behind,&viewport,&out));
}
static void test_render(void){
    project_point=mock_project;draw_polyline=mock_polyline;draw_line=mock_line;draw_text=mock_text;
    const MarkerViewport view={{0,0},{100,100}};
    const MarkerProjection projection={0,0,100,100};
    Entry entry={{50,0,50},0,0,0};
    draw_map_marker((void*)1,(void*)1,0,&view,&projection,&entry,9);
    assert(polylines==2&&lines==2&&labels==2);
    entry.radius=2;
    draw_map_marker((void*)1,(void*)1,0,&view,&projection,&entry,-1);
    assert(polylines==4&&lines==4&&labels==2&&projections==2);
    entry.position[0]=200;
    draw_map_marker((void*)1,(void*)1,0,&view,&projection,&entry,9);
    entry.position[2]=NAN;
    draw_map_marker((void*)1,(void*)1,0,&view,&projection,&entry,9);
    assert(polylines==4&&labels==2);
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
    links[2]=SERVER_ENTITY_LIMIT;
    assert(discover_reinforcements((uintptr_t)server,&unresolved)&&unresolved==1&&entry_count==1);
    human[0x100]=0;unresolved=0;
    assert(discover_reinforcements((uintptr_t)server,&unresolved)&&!unresolved&&!entry_count);
}
static void test_expanded_pool(void){
    static unsigned char server[0x2e8+8*MAX_SERVER_ENTITY_LIMIT];
    unsigned char trigger[0x220]={0},route[0x190]={0},human[0x108]={0};
    uintptr_t tv[]={0,native_trigger_type},wv[]={0,native_waypoints_type},hv[]={native_human_template_type,0};
    uint32_t target=11999;
    float point[3]={5,0,9},detail[3]={0,1,1.2f};
    put_ptr(server,0x28,server);
    put_ptr(human,0,hv);human[0x100]=1;
    put_ptr(trigger,0,tv);put_ptr(trigger,0x58,&target);trigger[0x60]=1;
    put_ptr(trigger,0x120,human);trigger[0x150]=1;
    put_ptr(route,0,wv);put_ptr(route,0x168,point);route[0x170]=1;
    put_ptr(route,0x180,detail);route[0x188]=1;
    put_ptr(server,0x2e8+8*11998,trigger);put_ptr(server,0x2e8+8*target,route);
    unsigned unresolved=0;
    native_pool_limit=MAX_SERVER_ENTITY_LIMIT;
    assert(discover_reinforcements((uintptr_t)server,&unresolved)&&!unresolved);
    assert(entry_count==1&&sources[0].id==11998);
    native_pool_limit=SERVER_ENTITY_LIMIT;
    assert(discover_reinforcements((uintptr_t)server,&unresolved)&&!unresolved&&!entry_count);
    native_pool_limit=MAX_SERVER_ENTITY_LIMIT+1;
    assert(!discover_reinforcements((uintptr_t)server,&unresolved));
    native_pool_limit=SERVER_ENTITY_LIMIT;
}
static void put_int(unsigned char *object,unsigned offset,int value){memcpy(object+offset,&value,4);}
int main(void){
    wchar_t temp[MAX_PATH],unique[MAX_PATH];assert(GetTempPathW(MAX_PATH,temp));assert(GetTempFileNameW(temp,L"r5o",0,unique));assert(DeleteFileW(unique));assert(CreateDirectoryW(unique,NULL));
    swprintf(test_directory,MAX_PATH,L"%ls\\",unique);
    DK2ML_API loader={0};loader.apiVersion=3;loader.ResolveSymbol=mock_resolve;loader.GetFieldOffset=mock_field;loader.GetConfigDir=mock_config;
    loader.GetGameVersion=mock_game_version;loader.Log=mock_log;loader.AddOption=mock_add;loader.PublishInterface=mock_publish;loader.Subscribe=mock_subscribe;loader.CreateSafeHook=mock_hook;loader.EnableHook=mock_enable;
    mock_version=113;assert(gameplay_overlay_init(&loader,NULL)!=0);
    mock_version=114;assert(gameplay_overlay_init(&loader,NULL)!=0);
    mock_version=112;loader.GetGameVersion=NULL;assert(gameplay_overlay_init(&loader,NULL)!=0);
    loader.GetGameVersion=mock_game_version;
    missing_render_symbol=true;assert(gameplay_overlay_init(&loader,NULL)!=0);
    assert(!subscriptions&&!published&&!options_added&&!hooks_created&&!hooks_enabled);
    missing_render_symbol=false;
    assert(gameplay_overlay_init(&loader,NULL)==0);assert(subscriptions==1&&published==1&&options_added==2&&overlay_enabled&&hooks_created==1&&hooks_enabled==1);
    *(bool*)enabled_option.value=false;enabled_option.onChange(&enabled_option,NULL);
    assert(!overlay_enabled&&GetPrivateProfileIntW(L"Overlay",L"Enabled",9,overlay_config)==0);
    *(bool*)enabled_option.value=true;enabled_option.onChange(&enabled_option,NULL);
    assert(GetPrivateProfileIntW(L"Overlay",L"Enabled",9,overlay_config)==1);
    Source source={1,7,9,0};
    strcpy(current_path,"same-map.xml");
    scan_started=true;entry_count=1;overlay_map_loaded(NULL,NULL);
    assert(!scan_started&&!entry_count&&!current_path[0]);
    // Real live_source logic on a small in-process fixture; no game functions run.
    unsigned char server[0x400]={0},object[0x220]={0};uintptr_t vtable[2]={0,image+0x2b91c0};uintptr_t object_pointer=(uintptr_t)object;
    memcpy(server+0x2e8+8,&object_pointer,8);uintptr_t vt=(uintptr_t)vtable;memcpy(object,&vt,8);
    put_int(object,0x10,1);float position[]={7,0,9};memcpy(object+0x6c,position,sizeof position);
    put_int(object,0x174,-1);put_int(object,0x178,1);put_int(object,0x1b8,8500);put_int(object,0x204,1);
    object[0x18c]=1;int32_t seconds=-1;assert(live_source((uintptr_t)server,&source,7000,&seconds)&&seconds==2);
    object[0x18c]=0;object[0x200]=1;seconds=-1;assert(!live_source((uintptr_t)server,&source,9000,&seconds));
    source.referenced=1;assert(live_source((uintptr_t)server,&source,9000,&seconds));source.referenced=0;
    object[0x18c]=1;put_int(object,0x174,3000);put_int(object,0x1bc,11500);
    seconds=-1;assert(live_source((uintptr_t)server,&source,9000,&seconds)&&seconds==3);
    put_int(object,0x1bc,-1);seconds=-1;
    assert(live_source((uintptr_t)server,&source,9000,&seconds)&&seconds==-1);
    vtable[1]=0;assert(live_source((uintptr_t)server,&source,9000,&seconds));
    test_discovery();
    test_expanded_pool();
    test_render();
    test_world_projection();
    test_menu();
    gameplay_overlay_shutdown();assert(DeleteFileW(overlay_config));assert(RemoveDirectoryW(unique));
    puts("PASS: in-game render submission, Escape-menu visibility, one projection per icon, countdown text and clipping, native discovery, grouped markers, rings, reverse links, registration/settings, same-map reset, first-wave and repeat countdown/completion and conservative unknown-source handling.");
    return 0;
}
