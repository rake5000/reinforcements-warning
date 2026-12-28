#ifndef R5K_MISSION_SETTINGS_MENU_H
#define R5K_MISSION_SETTINGS_MENU_H

typedef struct {float x,y;} MissionMenuSize;
static const DK2ML_API *mission_menu_api;
static const char *mission_menu_title;
static bool mission_menu_open,mission_menu_captured;
static int mission_window_flags;
static void (*mission_menu_draw)(void),(*mission_menu_reset)(void);
static bool (*mission_begin)(const char *,bool *,int);
static void (*mission_end)(void);
static bool (*mission_button)(const char *,const MissionMenuSize *);
static bool (*mission_button_ex)(const char *,const MissionMenuSize *,int);
static void (*mission_same_line)(float,float);
static void (*mission_separator)(void);
static void (*mission_spacing)(void);
static void **mission_imgui_context;
static int mission_io,mission_mouse,mission_keyboard;

static void mission_set_capture(bool capture){
    if(capture!=mission_menu_captured&&mission_menu_api->CaptureGameInput(capture)==DK2ML_OK)
        mission_menu_captured=capture;
}

static void mission_menu_close(void){
    mission_menu_open=false;
    mission_set_capture(false);
}

static bool mission_menu_available(void){
    return mission_menu_api->IsGameMenuOpen()&&!mission_menu_api->IsReplaying();
}

static void mission_menu_toggle(void *item,float x,float y,void *user){
    (void)item;(void)x;(void)y;(void)user;
    if(!mission_menu_available())return;
    if(mission_menu_open)mission_menu_close();
    else mission_menu_open=true;
}

static void mission_menu_gui_loaded(const DK2ML_Event *event,void *user){
    (void)event;(void)user;
    if(mission_menu_open)mission_menu_close();
}

static bool mission_footer_button(const char *label){
    const MissionMenuSize size={0,0};
    return mission_button?mission_button(label,&size):mission_button_ex(label,&size,0);
}

static bool mission_menu_wants_input(void){
    const unsigned char *context=*mission_imgui_context;
    if(!context)return false;
    bool mouse,keyboard;
    memcpy(&mouse,context+mission_io+mission_mouse,sizeof mouse);
    memcpy(&keyboard,context+mission_io+mission_keyboard,sizeof keyboard);
    return mouse||keyboard;
}

static void mission_menu_frame(const DK2ML_Event *event,void *user){
    (void)event;(void)user;
    if(!mission_menu_open)return;
    if(!mission_menu_available()){
        mission_menu_close();
        return;
    }
    if(mission_begin(mission_menu_title,&mission_menu_open,mission_window_flags)){
        mission_menu_draw();
        mission_spacing();
        mission_separator();
        mission_spacing();
        if(mission_footer_button("Reset this tab"))mission_menu_reset();
        mission_same_line(0,-1);
        if(mission_footer_button("Close"))mission_menu_open=false;
    }
    mission_end();
    if(mission_menu_open)mission_set_capture(mission_menu_wants_input());
    else mission_menu_close();
}

static bool register_mission_menu(const DK2ML_API *loader,const char *title,
                                  const char *normal,const char *hover,
                                  void (*draw)(void),void (*reset)(void)){
    if(!loader->AddMenuButton||!loader->IsGameMenuOpen||!loader->IsReplaying||
       !loader->CaptureGameInput||!loader->GetEnumValue||!loader->GetFieldOffset)return false;
    mission_begin=(void *)loader->ResolveSymbol("ImGui::Begin");
    mission_end=(void *)loader->ResolveSymbol("ImGui::End");
    mission_button=(void *)loader->ResolveSymbol("ImGui::Button");
    if(!mission_button)mission_button_ex=(void *)loader->ResolveSymbol("ImGui::ButtonEx");
    mission_same_line=(void *)loader->ResolveSymbol("ImGui::SameLine");
    mission_separator=(void *)loader->ResolveSymbol("ImGui::Separator");
    mission_spacing=(void *)loader->ResolveSymbol("ImGui::Spacing");
    mission_imgui_context=loader->ResolveSymbol("GImGui");
    mission_io=loader->GetFieldOffset("ImGuiContext","IO");
    mission_mouse=loader->GetFieldOffset("ImGuiIO","WantCaptureMouse");
    mission_keyboard=loader->GetFieldOffset("ImGuiIO","WantCaptureKeyboard");
    if(!mission_begin||!mission_end||(!mission_button&&!mission_button_ex)||!mission_same_line||
       !mission_separator||!mission_spacing||!mission_imgui_context||
       mission_io<0||mission_mouse<0||mission_keyboard<0)return false;

    const char *flags[]={"ImGuiWindowFlags_AlwaysAutoResize","ImGuiWindowFlags_NoSavedSettings"};
    for(unsigned i=0;i<sizeof flags/sizeof flags[0];i++){
        int64_t flag;
        if(loader->GetEnumValue("ImGuiWindowFlags_",flags[i],&flag)!=DK2ML_OK)return false;
        mission_window_flags|=(int)flag;
    }
    mission_menu_api=loader;
    mission_menu_title=title;
    mission_menu_draw=draw;
    mission_menu_reset=reset;
    const DK2ML_MenuButton button={
        .structSize=sizeof button,.tooltip=title,.icon=normal,.iconHover=hover,.onClick=mission_menu_toggle
    };
    return loader->Subscribe(DK2ML_EVENT_FRAME,mission_menu_frame,NULL)==DK2ML_OK&&
           loader->Subscribe(DK2ML_EVENT_GUI_LOADED,mission_menu_gui_loaded,NULL)==DK2ML_OK&&
           loader->AddMenuButton(&button)==DK2ML_OK;
}
#endif
