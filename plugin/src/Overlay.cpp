#include "Overlay.h"
#include "Config.h"
#include "OverhaulSystems.h"
#include <d3d11.h>
#include <dxgi.h>
#include <windows.h>
#include <MinHook.h>
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>
#include <cstring>
#include <algorithm>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace FO4Overhaul
{
    typedef HRESULT(__stdcall* PresentFn)(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags);
    static PresentFn oPresent = nullptr;

    static ID3D11Device* g_device = nullptr;
    static ID3D11DeviceContext* g_context = nullptr;
    static ID3D11RenderTargetView* g_rtv = nullptr;
    static HWND g_hwnd = nullptr;
    static WNDPROC oWndProc = nullptr;
    static bool g_imguiInit = false;

    static bool g_menuOpen = false;
    static bool g_viewerDiscretionPending = false;
    static bool g_initialApplied = false;
    static ULONGLONG g_lastTick = 0;

    // UI state
    static bool g_godMode = false;
    static bool g_infAmmo = false;
    static bool g_infCarry = false;
    static bool g_freezeTime = false;
    static float g_speedMult = 100.0f;
    static char g_itemSearch[64] = "";
    static int g_itemCat = 0;
    static int g_itemQty = 1;
    static int g_paIndex = 0;
    static bool g_paJetpack = true;
    static bool g_paMaxUpgrade = true;
    static bool g_paCores = true;

    static void SetMenuOpen(bool open)
    {
        if (g_menuOpen == open) return;
        g_menuOpen = open;
        if (GetConfig().pauseOnMenu)
        {
            QueueConsoleCommands({ open ? "sgtm 0.0001" : "sgtm 1.0" });
        }
    }

    static LRESULT __stdcall HookedWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        if (msg == WM_KEYDOWN && wParam == VK_F5 && !g_viewerDiscretionPending)
        {
            SetMenuOpen(!g_menuOpen);
            return 0;
        }

        if (g_viewerDiscretionPending || g_menuOpen)
        {
            if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
                return 1;

            switch (msg)
            {
            case WM_MOUSEMOVE:
            case WM_LBUTTONDOWN:
            case WM_LBUTTONUP:
            case WM_RBUTTONDOWN:
            case WM_RBUTTONUP:
            case WM_MOUSEWHEEL:
            case WM_KEYDOWN:
            case WM_KEYUP:
            case WM_CHAR:
                return 0;
            }
        }
        return CallWindowProcA(oWndProc, hWnd, msg, wParam, lParam);
    }

    static void DrawViewerDiscretionModal()
    {
        ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->Pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(vp->Size, ImGuiCond_Always);

        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.04f, 0.02f, 0.02f, 0.94f));
        if (ImGui::Begin("##ViewerDiscretion", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize))
        {
            float cx = vp->Size.x * 0.5f;
            float cy = vp->Size.y * 0.5f;

            ImGui::SetCursorPos(ImVec2(cx - 260, cy - 120));
            ImGui::BeginChild("##DiscretionBox", ImVec2(520, 240), true);

            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.25f, 0.25f, 1.0f));
            ImGui::TextWrapped("VIEWER DISCRETION ADVISED");
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::TextWrapped(
                "FO4 Ultimate Overhaul enables EXTREME GORE, dismemberment, blood pools, "
                "and brutal combat effects by default.\n\n"
                "You can adjust or disable gore anytime inside the F5 Mod Hub."
            );
            ImGui::Spacing();
            ImGui::Spacing();

            if (ImGui::Button("I Understand / Continue", ImVec2(-1, 44)))
            {
                g_viewerDiscretionPending = false;
                if (!g_initialApplied)
                {
                    g_initialApplied = true;
                    ApplyGoreAndCombatSettings();
                    ApplyEconomyAndSettlementSettings();
                }
            }
            ImGui::EndChild();
        }
        ImGui::End();
        ImGui::PopStyleColor();
    }

    static void DrawPlayerCheatsTab()
    {
        if (ImGui::Checkbox("God Mode (Inf Health & AP)", &g_godMode))
            QueueConsoleCommands({ "tgm" });

        if (ImGui::Checkbox("Infinite Carry Weight (99,999)", &g_infCarry))
            QueueConsoleCommands({ g_infCarry ? "player.setav carryweight 99999" : "player.setav carryweight 250" });

        if (ImGui::Checkbox("Freeze Time", &g_freezeTime))
            QueueConsoleCommands({ g_freezeTime ? "sgtm 0.0001" : "sgtm 1.0" });

        if (ImGui::SliderFloat("Player Speed (%)", &g_speedMult, 100.0f, 500.0f, "%.0f%%"))
            QueueConsoleCommands({ "player.setav speedmult " + std::to_string(static_cast<int>(g_speedMult)) });

        ImGui::Separator();
        if (ImGui::Button("Skip Cutscene / Restore Controls", ImVec2(240, 30)))
            QueueConsoleCommands({ "EnablePlayerControls", "cam" });
        ImGui::SameLine();
        if (ImGui::Button("Clear All Bounties", ImVec2(200, 30)))
            QueueConsoleCommands({ "player.paycrimegold 0 0" });

        if (ImGui::Button("Unlock All Map Markers", ImVec2(240, 30)))
            QueueConsoleCommands({ "tmm 1" });
        ImGui::SameLine();
        if (ImGui::Button("Skip +4 Hours", ImVec2(200, 30)))
            QueueConsoleCommands({ "set gamehour to gamehour + 4" });

        ImGui::Separator();
        ImGui::Text("Weather Control:");
        if (ImGui::Button("Clear Skies")) QueueConsoleCommands({ "fw 0000015E" });
        ImGui::SameLine();
        if (ImGui::Button("Radstorm")) QueueConsoleCommands({ "fw 001C3D5E" });
        ImGui::SameLine();
        if (ImGui::Button("Rain")) QueueConsoleCommands({ "fw 001CA7E4" });
        ImGui::SameLine();
        if (ImGui::Button("Fog")) QueueConsoleCommands({ "fw 001C3473" });
    }

    static void DrawGoreCombatTab()
    {
        auto& c = GetConfig();
        const char* presets[] = { "Vanilla", "Brutal", "Extreme" };
        int presetIdx = (c.gorePreset == "Extreme") ? 2 : (c.gorePreset == "Brutal" ? 1 : 0);
        if (ImGui::Combo("Gore Preset", &presetIdx, presets, 3))
            c.gorePreset = presets[presetIdx];

        ImGui::Checkbox("Boosted Dismemberment & Decapitation", &c.boostDismemberment);
        ImGui::Checkbox("Extra Blood Splatter & Pools", &c.extraBloodSplatter);
        ImGui::Checkbox("Bloody Mess Explosions & Gibs", &c.bloodyMessExplosions);
        ImGui::Checkbox("NPC Bleed-Out on Low HP", &c.npcBleedOut);

        ImGui::Separator();
        const char* aiModes[] = { "Vanilla", "Aggressive", "Hardcore" };
        int aiIdx = (c.aiDifficulty == "Hardcore") ? 2 : (c.aiDifficulty == "Aggressive" ? 1 : 0);
        if (ImGui::Combo("AI Difficulty", &aiIdx, aiModes, 3))
            c.aiDifficulty = aiModes[aiIdx];

        ImGui::SliderFloat("Headshot Damage Mult", &c.headshotMultiplier, 1.0f, 5.0f, "%.1fx");

        if (ImGui::Button("Apply Gore & AI Settings Now", ImVec2(-1, 34)))
        {
            SaveConfig();
            ApplyGoreAndCombatSettings();
        }
    }

    static void DrawSquadTab()
    {
        auto& c = GetConfig();
        auto& st = GetSyndicateState();
        ImGui::Text("Squad Size: %d / %d", st.squadCount, c.maxSquadSize);
        ImGui::Checkbox("Squad Members Essential (Invincible)", &c.squadEssential);

        if (ImGui::Button("Recruit Crosshair NPC", ImVec2(220, 32)))
        {
            if (st.squadCount < c.maxSquadSize)
            {
                st.squadCount++;
                QueueConsoleCommands({
                    "SetPlayerTeammate 1",
                    c.squadEssential ? "SetEssential 1" : "SetEssential 0"
                });
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Spawn Mercenary Ally", ImVec2(220, 32)))
        {
            if (st.squadCount < c.maxSquadSize)
            {
                st.squadCount++;
                QueueConsoleCommands({ "player.placeatme 0003F2BA 1" });
            }
        }

        ImGui::Separator();
        ImGui::Text("Squad Commands:");
        if (ImGui::Button("Follow Me", ImVec2(140, 28))) QueueConsoleCommands({ "SetPlayerTeammate 1" });
        ImGui::SameLine();
        if (ImGui::Button("Hold Position", ImVec2(140, 28))) QueueConsoleCommands({ "SetActorValue WaitingForPlayer 1" });
        ImGui::SameLine();
        if (ImGui::Button("Attack / Charge", ImVec2(140, 28))) QueueConsoleCommands({ "SetActorValue Aggression 2" });

        if (ImGui::Button("Dismiss Selected NPC", ImVec2(220, 28)))
        {
            if (st.squadCount > 0) st.squadCount--;
            QueueConsoleCommands({ "SetPlayerTeammate 0" });
        }
    }

    static void DrawSyndicateTab()
    {
        auto& c = GetConfig();
        auto& st = GetSyndicateState();

        static char synName[64] = "";
        if (synName[0] == '\0') std::strncpy(synName, c.syndicateName.c_str(), sizeof(synName) - 1);
        if (ImGui::InputText("Syndicate Name", synName, sizeof(synName)))
            c.syndicateName = synName;

        const char* styles[] = { "Raiders", "Gunners", "Minutemen" };
        int sIdx = (c.syndicateStyle == "Minutemen") ? 2 : (c.syndicateStyle == "Gunners" ? 1 : 0);
        if (ImGui::Combo("Faction Style", &sIdx, styles, 3))
            c.syndicateStyle = styles[sIdx];

        ImGui::Checkbox("Auto-Deposit Daily Tribute", &c.autoDepositTribute);
        ImGui::Checkbox("Random Rival Faction Raids", &c.randomFactionRaids);
        ImGui::Checkbox("Rivals Can Recapture Settlements", &c.rivalsRecaptureSettlements);

        ImGui::Separator();
        ImGui::Text("Claimed Settlements: %zu | Stash: %d Caps, %d Chems",
            st.claimedSettlements.size(), st.stashCaps, st.stashChems);

        if (!c.autoDepositTribute && st.stashCaps > 0)
        {
            if (ImGui::Button("Collect Syndicate Stash", ImVec2(-1, 30)))
            {
                QueueConsoleCommands({
                    "player.additem 0000000F " + std::to_string(st.stashCaps),
                    "player.additem 000366C5 " + std::to_string(st.stashChems)
                });
                st.stashCaps = 0;
                st.stashChems = 0;
            }
        }

        ImGui::BeginChild("##ClaimList", ImVec2(0, 120), true);
        for (const char* sName : GetSettlementNames())
        {
            auto it = std::find(st.claimedSettlements.begin(), st.claimedSettlements.end(), std::string(sName));
            bool claimed = (it != st.claimedSettlements.end());
            if (ImGui::Button((claimed ? "[CLAIMED] " : "Claim: ") + std::string(sName)))
            {
                if (claimed) st.claimedSettlements.erase(it);
                else st.claimedSettlements.push_back(sName);
            }
        }
        ImGui::EndChild();

        ImGui::Separator();
        ImGui::Text("Trigger Rival Faction Raid:");
        if (ImGui::Button("Raiders")) SpawnRivalRaid(0);
        ImGui::SameLine();
        if (ImGui::Button("Gunners")) SpawnRivalRaid(1);
        ImGui::SameLine();
        if (ImGui::Button("Super Mutants")) SpawnRivalRaid(2);
        ImGui::SameLine();
        if (ImGui::Button("Synths")) SpawnRivalRaid(3);
        ImGui::SameLine();
        if (ImGui::Button("BOS")) SpawnRivalRaid(4);

        ImGui::Separator();
        ImGui::Text("Black Market Contracts:");
        if (ImGui::Button("Smuggling Run (+500 Caps)"))
            QueueConsoleCommands({ "player.additem 0000000F 500", "player.additem 000366C0 5" });
        ImGui::SameLine();
        if (ImGui::Button("Bounty Hunt (+800 Caps)"))
        {
            SpawnRivalRaid(1);
            QueueConsoleCommands({ "player.additem 0000000F 800" });
        }
        ImGui::SameLine();
        if (ImGui::Button("Supply Drop"))
            QueueConsoleCommands({ "player.additem 00023736 10", "player.additem 00075FE4 3" });
    }

    static void DrawSettlementsEconomyTab()
    {
        auto& c = GetConfig();
        ImGui::Checkbox("Unlimited Settlement Build Budget", &c.unlimitedSettlementBudget);
        ImGui::Checkbox("0 Fusion Core Drain", &c.zeroFusionCoreDrain);
        ImGui::SliderFloat("Economy Multiplier", &c.economyMultiplier, 1.0f, 10.0f, "%.1fx");

        if (ImGui::Button("Apply Settlement & Economy Settings", ImVec2(-1, 32)))
        {
            SaveConfig();
            ApplyEconomyAndSettlementSettings();
        }

        ImGui::Separator();
        if (ImGui::Button("Give All Building Shipments (+500 Materials)", ImVec2(-1, 32)))
        {
            QueueConsoleCommands({
                "player.additem 001EC66E 5", // Steel
                "player.additem 001EC66F 5", // Wood
                "player.additem 001EC66C 5", // Concrete
                "player.additem 001EC668 5", // Copper
                "player.additem 001EC66A 5", // Aluminum
                "player.additem 001EC66B 5"  // Adhesive
            });
        }
    }

    static void DrawItemsPowerArmorTab()
    {
        ImGui::Text("Caps & Currency:");
        if (ImGui::Button("+1,000 Caps")) GiveItemById("0000000F", 1000);
        ImGui::SameLine();
        if (ImGui::Button("+10,000 Caps")) GiveItemById("0000000F", 10000);
        ImGui::SameLine();
        if (ImGui::Button("+100,000 Caps")) GiveItemById("0000000F", 100000);
        ImGui::SameLine();
        if (ImGui::Button("Inf Caps (999,999)")) GiveItemById("0000000F", 999999);

        ImGui::Separator();
        ImGui::Text("Power Armor Spawner:");
        const auto& pas = GetPowerArmorCatalog();
        const char* paNames[] = { "T-45", "T-51", "T-60", "X-01", "Raider" };
        ImGui::Combo("Armor Model", &g_paIndex, paNames, 5);
        ImGui::Checkbox("Jetpack", &g_paJetpack);
        ImGui::SameLine();
        ImGui::Checkbox("Max Upgrade Materials", &g_paMaxUpgrade);
        ImGui::SameLine();
        ImGui::Checkbox("5x Fusion Cores", &g_paCores);

        if (ImGui::Button("Spawn Power Armor Set & Frame", ImVec2(-1, 32)))
            SpawnPowerArmorSet(g_paIndex, g_paJetpack, g_paMaxUpgrade, g_paCores);

        ImGui::Separator();
        ImGui::Text("Item Spawner:");
        ImGui::InputText("Search Item", g_itemSearch, sizeof(g_itemSearch));
        const char* cats[] = { "All", "Weapon", "Ammo", "Chem", "Junk" };
        ImGui::Combo("Category", &g_itemCat, cats, 5);
        ImGui::SliderInt("Quantity", &g_itemQty, 1, 100);

        ImGui::BeginChild("##ItemList", ImVec2(0, 150), true);
        for (const auto& item : GetItemCatalog())
        {
            if (g_itemCat != 0 && std::string(item.category) != cats[g_itemCat]) continue;
            if (g_itemSearch[0] != '\0')
            {
                std::string n = item.name;
                std::string q = g_itemSearch;
                std::transform(n.begin(), n.end(), n.begin(), ::tolower);
                std::transform(q.begin(), q.end(), q.begin(), ::tolower);
                if (n.find(q) == std::string::npos) continue;
            }

            if (ImGui::Button(("+" + std::to_string(g_itemQty) + " " + item.name).c_str()))
                GiveItemById(item.formId, g_itemQty);
        }
        ImGui::EndChild();
    }

    static void DrawFastTravelTab()
    {
        ImGui::Text("Fast Travel / Teleport (coc):");
        ImGui::BeginChild("##LocList", ImVec2(0, 320), true);
        for (const auto& loc : GetLocationCatalog())
        {
            if (ImGui::Button(loc.name, ImVec2(-1, 28)))
            {
                SetMenuOpen(false);
                QueueConsoleCommands({ "coc " + std::string(loc.cellId) });
            }
        }
        ImGui::EndChild();
    }

    static HRESULT __stdcall HookedPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags)
    {
        if (!g_imguiInit)
        {
            if (SUCCEEDED(pSwapChain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&g_device))))
            {
                g_device->GetImmediateContext(&g_context);
                DXGI_SWAP_CHAIN_DESC sd{};
                pSwapChain->GetDesc(&sd);
                g_hwnd = sd.OutputWindow;

                ID3D11Texture2D* pBackBuffer = nullptr;
                if (SUCCEEDED(pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&pBackBuffer))))
                {
                    g_device->CreateRenderTargetView(pBackBuffer, nullptr, &g_rtv);
                    pBackBuffer->Release();
                }

                oWndProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrA(g_hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(HookedWndProc)));

                IMGUI_CHECKVERSION();
                ImGui::CreateContext();
                ImGui::StyleColorsDark();
                ImGui_ImplWin32_Init(g_hwnd);
                ImGui_ImplDX11_Init(g_device, g_context);

                g_viewerDiscretionPending = GetConfig().showViewerDiscretion;
                g_lastTick = GetTickCount64();
                g_imguiInit = true;
            }
        }

        if (g_imguiInit)
        {
            ULONGLONG now = GetTickCount64();
            float dt = static_cast<float>(now - g_lastTick) / 1000.0f;
            g_lastTick = now;

            TickConsoleQueue();
            if (!g_menuOpen && !g_viewerDiscretionPending)
                TickSyndicateTimers(dt);

            if (g_viewerDiscretionPending || g_menuOpen)
            {
                ImGui_ImplDX11_NewFrame();
                ImGui_ImplWin32_NewFrame();
                ImGui::NewFrame();
                ImGui::GetIO().MouseDrawCursor = true;

                if (g_viewerDiscretionPending)
                {
                    DrawViewerDiscretionModal();
                }
                else if (g_menuOpen)
                {
                    ImGui::SetNextWindowSize(ImVec2(660, 520), ImGuiCond_FirstUseEver);
                    if (ImGui::Begin("FO4 ULTIMATE OVERHAUL (F5)", &g_menuOpen))
                    {
                        if (ImGui::BeginTabBar("##MainTabs"))
                        {
                            if (ImGui::BeginTabItem("Player & Cheats")) { DrawPlayerCheatsTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Gore & AI")) { DrawGoreCombatTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Squad")) { DrawSquadTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Syndicate")) { DrawSyndicateTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Settlements")) { DrawSettlementsEconomyTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Items & PA")) { DrawItemsPowerArmorTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Fast Travel")) { DrawFastTravelTab(); ImGui::EndTabItem(); }
                            ImGui::EndTabBar();
                        }
                    }
                    ImGui::End();
                    if (!g_menuOpen) SetMenuOpen(false);
                }

                ImGui::Render();
                g_context->OMSetRenderTargets(1, &g_rtv, nullptr);
                ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            }
        }

        return oPresent(pSwapChain, SyncInterval, Flags);
    }

    bool InitializeOverlayHook()
    {
        WNDCLASSEXA wc{ sizeof(WNDCLASSEXA), CS_CLASSDC, DefWindowProcA, 0, 0, GetModuleHandleA(nullptr), nullptr, nullptr, nullptr, nullptr, "FO4UODummy", nullptr };
        RegisterClassExA(&wc);
        HWND dummy = CreateWindowA(wc.lpszClassName, "", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);

        DXGI_SWAP_CHAIN_DESC sd{};
        sd.BufferCount = 1;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow = dummy;
        sd.SampleDesc.Count = 1;
        sd.Windowed = TRUE;
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        IDXGISwapChain* pSwap = nullptr;
        ID3D11Device* pDev = nullptr;
        ID3D11DeviceContext* pCtx = nullptr;
        D3D_FEATURE_LEVEL fl{};

        HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
            D3D11_SDK_VERSION, &sd, &pSwap, &pDev, &fl, &pCtx);

        if (FAILED(hr) || !pSwap)
        {
            DestroyWindow(dummy);
            UnregisterClassA(wc.lpszClassName, wc.hInstance);
            return false;
        }

        void** vtable = *reinterpret_cast<void***>(pSwap);
        void* presentAddr = vtable[8];

        pSwap->Release();
        pDev->Release();
        pCtx->Release();
        DestroyWindow(dummy);
        UnregisterClassA(wc.lpszClassName, wc.hInstance);

        if (MH_Initialize() != MH_OK) return false;
        if (MH_CreateHook(presentAddr, reinterpret_cast<void*>(&HookedPresent), reinterpret_cast<void**>(&oPresent)) != MH_OK) return false;
        if (MH_EnableHook(presentAddr) != MH_OK) return false;

        return true;
    }

    void ShutdownOverlayHook()
    {
        MH_DisableHook(MH_ALL_HOOKS);
        MH_Uninitialize();
    }
}
