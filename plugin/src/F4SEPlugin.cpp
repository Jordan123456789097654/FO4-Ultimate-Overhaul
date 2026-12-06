#include <windows.h>
#include <cstdint>
#include <thread>
#include "Config.h"
#include "Overlay.h"

struct F4SEPluginVersionData
{
    uint32_t dataVersion;
    uint32_t pluginVersion;
    char name[256];
    char author[256];
    uint32_t addressIndependence;
    uint32_t structureIndependence;
    uint32_t compatibleVersions[16];
    uint32_t seVersionRequired;
    uint32_t reservedNonBreaking;
    uint32_t reserved[16];
};

struct F4SEInterface
{
    uint32_t f4seVersion;
    uint32_t runtimeVersion;
    uint32_t editorVersion;
    uint32_t isEditor;
};

extern "C" __declspec(dllexport) F4SEPluginVersionData F4SEPlugin_Version = {
    1,
    110,
    "FO4UltimateOverhaul",
    "Jordan",
    1, // address independent (no game addresses used)
    1, // no game structs used
    { 0 },
    0,
    0,
    { 0 }
};

extern "C" __declspec(dllexport) bool F4SEPlugin_Load(const F4SEInterface* f4se)
{
    FO4Overhaul::LoadConfig();
    FO4Overhaul::LoadState();
    std::thread([]()
    {
        Sleep(2500);
        FO4Overhaul::InitializeOverlayHook();
    }).detach();
    return true;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    if (ul_reason_for_call == DLL_PROCESS_DETACH)
    {
        FO4Overhaul::SaveConfig();
        FO4Overhaul::SaveState();
        FO4Overhaul::ShutdownOverlayHook();
    }
    return TRUE;
}
