#define R5K_GAMEPLAY_NATIVE
#include "overlay.c"

DK2ML_PLUGIN_MANIFEST(3,"Reinforcements Warning","0.4.11-dev","Rake5000","",116);

DK2ML_EXPORT int DK2ML_PluginInit(const DK2ML_API *loader,const DK2ML_PluginInfo *info){
    if(!loader||loader->apiVersion<3)return 1;
    HMODULE suite=GetModuleHandleW(L"Rake5000GameplayTweaks.dll");
    if(suite&&!GetProcAddress(suite,"Rake5000GameplayTweaksWithoutOverlay")){
        loader->Log("Reinforcement Overlay requires a Gameplay Tweaks build without the embedded overlay.");
        return 1;
    }
    return gameplay_overlay_init(loader,info);
}

BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID reserved){
    (void)instance;
    if(reason==DLL_PROCESS_DETACH&&!reserved)gameplay_overlay_shutdown();
    return TRUE;
}
