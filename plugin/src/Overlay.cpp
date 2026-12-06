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
    static bool g_infCarry = false;
    static bool g_noClip = false;
    static bool g_freeCam = false;
    static bool g_freezeTime = false;
    static float g_timeScale = 1.0f;
    static float g_speedMult = 100.0f;
    static float g_jumpMult = 1.0f;
    static int g_raidCount = 4;
    static char g_itemSearch[64] = "";
    static int g_itemCat = 0;
    static int g_itemQty = 1;
    static int g_paIndex = 0;
    static bool g_paJetpack = true;
    static bool g_paMaxUpgrade = true;
    static bool g_paCores = true;

    static void ApplyVaultStyle()
    {
        ImGuiStyle& st = ImGui::GetStyle();
        st.WindowRounding = 8.0f;
        st.ChildRounding = 6.0f;
        st.FrameRounding = 4.0f;
        st.GrabRounding = 4.0f;
        st.TabRounding = 4.0f;
        st.WindowPadding = ImVec2(14, 12);
        st.FramePadding = ImVec2(10, 5);
        st.ItemSpacing = ImVec2(8, 7);

        ImVec4* c = st.Colors;
        c[ImGuiCol_WindowBg] = ImVec4(0.07f, 0.09f, 0.12f, 0.96f);
        c[ImGuiCol_ChildBg] = ImVec4(0.10f, 0.12f, 0.16f, 0.90f);
        c[ImGuiCol_TitleBg] = ImVec4(0.09f, 0.14f, 0.20f, 1.00f);
        c[ImGuiCol_TitleBgActive] = ImVec4(0.11f, 0.22f, 0.34f, 1.00f);
        c[ImGuiCol_Button] = ImVec4(0.16f, 0.27f, 0.38f, 1.00f);
        c[ImGuiCol_ButtonHovered] = ImVec4(0.22f, 0.42f, 0.58f, 1.00f);
        c[ImGuiCol_ButtonActive] = ImVec4(0.14f, 0.55f, 0.72f, 1.00f);
        c[ImGuiCol_Tab] = ImVec4(0.12f, 0.18f, 0.26f, 1.00f);
        c[ImGuiCol_TabHovered] = ImVec4(0.22f, 0.42f, 0.58f, 1.00f);
        c[ImGuiCol_TabActive] = ImVec4(0.18f, 0.48f, 0.65f, 1.00f);
        c[ImGuiCol_CheckMark] = ImVec4(0.22f, 0.85f, 0.48f, 1.00f);
        c[ImGuiCol_SliderGrab] = ImVec4(0.22f, 0.74f, 0.96f, 1.00f);
        c[ImGuiCol_Header] = ImVec4(0.16f, 0.32f, 0.46f, 1.00f);
    }

    static void SetMenuOpen(bool open)
    {
        if (g_menuOpen == open) return;
        g_menuOpen = open;
        if (GetConfig().pauseOnMenu)
        {
            QueueConsoleCommands({ open ? "sgtm 0.0001" : ("sgtm " + std::to_string(g_freezeTime ? 0.0001f : g_timeScale)) });
        }
    }

    static LRESULT __stdcall HookedWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        if (msg == WM_KEYDOWN && wParam == VK_F5 && !g_viewerDiscretionPending)
        {
            SetMenuOpen(!g_menuOpen);
            return 0;
        }

        // Quick hotkeys (work with the menu closed)
        if (msg == WM_KEYDOWN && !g_menuOpen && !g_viewerDiscretionPending && GetConfig().enableCheatsModule)
        {
            if (wParam == VK_F6)
            {
                QueueConsoleCommands({ "player.resethealth", "player.setav rads 0" });
                return 0;
            }
            if (wParam == VK_F7)
            {
                g_godMode = !g_godMode;
                QueueConsoleCommands({ "tgm" });
                return 0;
            }
            if (wParam == VK_F8)
            {
                QueueConsoleCommands({ "EnablePlayerControls", "cam" });
                return 0;
            }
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

        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.04f, 0.02f, 0.02f, 0.95f));
        if (ImGui::Begin("##ViewerDiscretion", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize))
        {
            float cx = vp->Size.x * 0.5f;
            float cy = vp->Size.y * 0.5f;

            ImGui::SetCursorPos(ImVec2(cx - 280, cy - 135));
            ImGui::BeginChild("##DiscretionBox", ImVec2(560, 270), true);

            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.25f, 0.25f, 1.0f));
            ImGui::TextWrapped("VIEWER DISCRETION ADVISED — EXTREME GORE & VIOLENCE");
            ImGui::PopStyleColor();
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::TextWrapped(
                "FO4 Ultimate Overhaul enables EXTREME GORE, high-chance dismemberment, "
                "extra blood splatter & pools, Bloody Mess gibs, and lethal AI combat by default.\n\n"
                "Press F5 anytime in-game to open the Ultimate Overhaul Hub, adjust gore/AI difficulty, "
                "command your squad, manage your Wasteland Syndicate, or spawn items & Power Armor."
            );
            ImGui::Spacing();
            ImGui::Spacing();

            if (ImGui::Button("I Understand / Continue", ImVec2(-1, 46)))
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
        ImGui::SameLine();
        if (ImGui::Checkbox("Inf Carry Weight", &g_infCarry))
            QueueConsoleCommands({ g_infCarry ? "player.setav carryweight 99999" : "player.setav carryweight 250" });

        if (ImGui::Checkbox("NoClip / Ghost (tcl)", &g_noClip))
            QueueConsoleCommands({ "tcl" });
        ImGui::SameLine();
        if (ImGui::Checkbox("Free Camera (tfc)", &g_freeCam))
            QueueConsoleCommands({ "tfc" });

        if (ImGui::Button("Full Heal + Cure Rads & Addictions", ImVec2(280, 28)))
            QueueConsoleCommands({ "player.resethealth", "player.setav rads 0", "player.cureall" });
        ImGui::SameLine();
        if (ImGui::Button("Clear All Bounties", ImVec2(180, 28)))
            QueueConsoleCommands({ "player.paycrimegold 0 0" });

        ImGui::Separator();
        if (ImGui::SliderFloat("Move Speed (%)", &g_speedMult, 100.0f, 500.0f, "%.0f%%"))
            QueueConsoleCommands({ "player.setav speedmult " + std::to_string(static_cast<int>(g_speedMult)) });
        if (ImGui::SliderFloat("Jump Height", &g_jumpMult, 1.0f, 5.0f, "%.1fx"))
            QueueConsoleCommands({ "setgs fJumpHeightMin " + std::to_string(76.0f * g_jumpMult) });

        ImGui::Separator();
        if (ImGui::Checkbox("Freeze World Time", &g_freezeTime))
            QueueConsoleCommands({ g_freezeTime ? "sgtm 0.0001" : ("sgtm " + std::to_string(g_timeScale)) });
        if (ImGui::SliderFloat("Time Speed", &g_timeScale, 0.1f, 5.0f, "%.1fx"))
        {
            if (!g_freezeTime && !GetConfig().pauseOnMenu)
                QueueConsoleCommands({ "sgtm " + std::to_string(g_timeScale) });
        }

        if (ImGui::Button("Dawn (06:00)")) QueueConsoleCommands({ "set gamehour to 6" });
        ImGui::SameLine();
        if (ImGui::Button("Noon (12:00)")) QueueConsoleCommands({ "set gamehour to 12" });
        ImGui::SameLine();
        if (ImGui::Button("Dusk (18:00)")) QueueConsoleCommands({ "set gamehour to 18" });
        ImGui::SameLine();
        if (ImGui::Button("Midnight (00:00)")) QueueConsoleCommands({ "set gamehour to 0" });

        ImGui::Separator();
        if (ImGui::Button("Skip Cutscene / Restore Controls", ImVec2(240, 28)))
            QueueConsoleCommands({ "EnablePlayerControls", "cam" });
        ImGui::SameLine();
        if (ImGui::Button("Unlock All Map Markers", ImVec2(220, 28)))
            QueueConsoleCommands({ "tmm 1" });

        ImGui::Text("Weather:");
        ImGui::SameLine();
        if (ImGui::Button("Clear")) QueueConsoleCommands({ "fw 0000015E" });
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
        ImGui::Text("Active Squad: %d / %d", st.squadCount, c.maxSquadSize);
        if (ImGui::Checkbox("Squad Essential (Invincible)", &c.squadEssential))
            SaveConfig();

        if (ImGui::Button("Recruit Crosshair NPC", ImVec2(220, 30)))
        {
            if (st.squadCount < c.maxSquadSize)
            {
                st.squadCount++;
                SaveState();
                QueueConsoleCommands({
                    "SetPlayerTeammate 1",
                    c.squadEssential ? "SetEssential 1" : "SetEssential 0"
                });
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Spawn Mercenary Ally", ImVec2(220, 30)))
        {
            if (st.squadCount < c.maxSquadSize)
            {
                st.squadCount++;
                SaveState();
                QueueConsoleCommands({ "player.placeatme 0003F2BA 1" });
            }
        }

        ImGui::Separator();
        ImGui::Text("Squad Orders:");
        if (ImGui::Button("Follow Me", ImVec2(140, 28))) QueueConsoleCommands({ "SetPlayerTeammate 1" });
        ImGui::SameLine();
        if (ImGui::Button("Hold Position", ImVec2(140, 28))) QueueConsoleCommands({ "SetActorValue WaitingForPlayer 1" });
        ImGui::SameLine();
        if (ImGui::Button("Attack / Charge", ImVec2(140, 28))) QueueConsoleCommands({ "SetActorValue Aggression 2" });

        if (ImGui::Button("Supply Squad (Stimpaks + Ammo)", ImVec2(240, 28)))
            QueueConsoleCommands({ "additem 00023736 5", "additem 0001F66A 100" });
        ImGui::SameLine();
        if (ImGui::Button("Dismiss Selected NPC", ImVec2(200, 28)))
        {
            if (st.squadCount > 0) st.squadCount--;
            SaveState();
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

        ImGui::Text("Syndicate Rank: %s | Claimed: %zu/15 | Stash: %d Caps, %d Chems",
            GetSyndicateRank(static_cast<int>(st.claimedSettlements.size())),
            st.claimedSettlements.size(), st.stashCaps, st.stashChems);

        ImGui::Checkbox("Auto-Deposit Tribute", &c.autoDepositTribute);
        ImGui::SameLine();
        ImGui::Checkbox("Random Raids", &c.randomFactionRaids);
        ImGui::SameLine();
        ImGui::Checkbox("Rival Recaptures", &c.rivalsRecaptureSettlements);

        if (!c.autoDepositTribute && st.stashCaps > 0)
        {
            if (ImGui::Button("Collect Syndicate Stash", ImVec2(-1, 28)))
            {
                QueueConsoleCommands({
                    "player.additem 0000000F " + std::to_string(st.stashCaps),
                    "player.additem 000366C5 " + std::to_string(st.stashChems)
                });
                st.stashCaps = 0;
                st.stashChems = 0;
                SaveState();
            }
        }

        ImGui::BeginChild("##ClaimList", ImVec2(0, 110), true);
        for (const char* sName : GetSettlementNames())
        {
            auto it = std::find(st.claimedSettlements.begin(), st.claimedSettlements.end(), std::string(sName));
            bool claimed = (it != st.claimedSettlements.end());
            if (ImGui::Button(((claimed ? "[CLAIMED] " : "Claim: ") + std::string(sName)).c_str()))
            {
                if (claimed) st.claimedSettlements.erase(it);
                else st.claimedSettlements.push_back(sName);
                SaveState();
            }
        }
        ImGui::EndChild();

        ImGui::Separator();
        ImGui::SliderInt("Raid Wave Size", &g_raidCount, 1, 15);
        if (ImGui::Button("Raiders")) SpawnRivalRaid(0, g_raidCount);
        ImGui::SameLine();
        if (ImGui::Button("Gunners")) SpawnRivalRaid(1, g_raidCount);
        ImGui::SameLine();
        if (ImGui::Button("Super Mutants")) SpawnRivalRaid(2, g_raidCount);
        ImGui::SameLine();
        if (ImGui::Button("Synths")) SpawnRivalRaid(3, g_raidCount);
        ImGui::SameLine();
        if (ImGui::Button("BOS")) SpawnRivalRaid(4, g_raidCount);
        ImGui::SameLine();
        if (ImGui::Button("Deathclaws")) SpawnRivalRaid(5, g_raidCount);

        ImGui::Separator();
        ImGui::Text("Black Market Contracts:");
        if (ImGui::Button("Smuggling Run (+500 Caps + Jet)"))
            QueueConsoleCommands({ "player.additem 0000000F 500", "player.additem 000366C0 5" });
        ImGui::SameLine();
        if (ImGui::Button("Bounty Hunt (+800 Caps + Ambush)"))
        {
            SpawnRivalRaid(1, 3);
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
        if (ImGui::Button("Give All Building Shipments (+500 Each Material)", ImVec2(-1, 32)))
        {
            QueueConsoleCommands({
                "player.additem 001EC66E 5",
                "player.additem 001EC66F 5",
                "player.additem 001EC66C 5",
                "player.additem 001EC668 5",
                "player.additem 001EC66A 5",
                "player.additem 001EC66B 5",
                "player.additem 001EC665 5",
                "player.additem 001EC669 5",
                "player.additem 001EC66D 5"
            });
        }
    }

    static void DrawItemsPowerArmorTab()
    {
        ImGui::Text("Caps:");
        ImGui::SameLine();
        if (ImGui::Button("+1K")) GiveItemById("0000000F", 1000);
        ImGui::SameLine();
        if (ImGui::Button("+10K")) GiveItemById("0000000F", 10000);
        ImGui::SameLine();
        if (ImGui::Button("+100K")) GiveItemById("0000000F", 100000);
        ImGui::SameLine();
        if (ImGui::Button("Inf Caps (999K)")) GiveItemById("0000000F", 999999);

        ImGui::Separator();
        ImGui::Text("Power Armor Spawner:");
        const char* paNames[] = { "T-45", "T-51", "T-60", "X-01", "Raider" };
        ImGui::Combo("Model", &g_paIndex, paNames, 5);
        ImGui::Checkbox("Jetpack", &g_paJetpack);
        ImGui::SameLine();
        ImGui::Checkbox("Max Upgrade Mats", &g_paMaxUpgrade);
        ImGui::SameLine();
        ImGui::Checkbox("5x Fusion Cores", &g_paCores);
        if (ImGui::Button("Spawn Power Armor Set & Frame", ImVec2(-1, 30)))
            SpawnPowerArmorSet(g_paIndex, g_paJetpack, g_paMaxUpgrade, g_paCores);

        ImGui::Separator();
        ImGui::Text("Item Spawner (Search & Categories):");
        ImGui::InputText("Search", g_itemSearch, sizeof(g_itemSearch));
        const char* cats[] = { "All", "Weapon", "Armor", "Ammo", "Chem", "Junk" };
        ImGui::Combo("Category", &g_itemCat, cats, 6);
        ImGui::SliderInt("Qty", &g_itemQty, 1, 100);

        ImGui::BeginChild("##ItemList", ImVec2(0, 120), true);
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

        ImGui::Separator();
        ImGui::Text("Spawn Legendary Mod (Attach at Workbench):");
        for (const auto& leg : GetLegendaryCatalog())
        {
            if (ImGui::Button(leg.name))
                GiveItemById(leg.omodId, 1);
        }
    }

    static void DrawFastTravelTab()
    {
        ImGui::Text("Commonwealth Fast Travel (coc):");
        ImGui::BeginChild("##LocList", ImVec2(0, 340), true);
        for (const auto& loc : GetLocationCatalog())
        {
            if (ImGui::Button(loc.name, ImVec2(-1, 26)))
            {
                SetMenuOpen(false);
                QueueConsoleCommands({ "coc " + std::string(loc.cellId) });
            }
        }
        ImGui::EndChild();
    }

    // ------------------------------------------------------------------ Character
    static int g_special[7] = { 10, 10, 10, 10, 10, 10, 10 };
    static int g_level = 100;
    static int g_xpAmount = 5000;
    static bool g_infAmmoMode = false;
    static bool g_oneHitKill = false;
    static bool g_noFallDamage = false;
    static bool g_stealthAlways = false;

    static void DrawCharacterTab()
    {
        const char* names[7] = { "Strength", "Perception", "Endurance", "Charisma", "Intelligence", "Agility", "Luck" };
        const char* ids[7] = { "strength", "perception", "endurance", "charisma", "intelligence", "agility", "luck" };

        ImGui::Text("S.P.E.C.I.A.L.");
        for (int i = 0; i < 7; ++i)
        {
            if (ImGui::SliderInt(names[i], &g_special[i], 1, 100))
                QueueConsoleCommands({ std::string("player.setav ") + ids[i] + " " + std::to_string(g_special[i]) });
        }
        if (ImGui::Button("Max All SPECIAL (100)", ImVec2(220, 28)))
        {
            std::vector<std::string> cmds;
            for (int i = 0; i < 7; ++i) { g_special[i] = 100; cmds.push_back(std::string("player.setav ") + ids[i] + " 100"); }
            QueueConsoleCommands(cmds);
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset SPECIAL (5)", ImVec2(180, 28)))
        {
            std::vector<std::string> cmds;
            for (int i = 0; i < 7; ++i) { g_special[i] = 5; cmds.push_back(std::string("player.setav ") + ids[i] + " 5"); }
            QueueConsoleCommands(cmds);
        }

        ImGui::Separator();
        ImGui::SliderInt("Level", &g_level, 1, 275);
        ImGui::SameLine();
        if (ImGui::Button("Set Level")) QueueConsoleCommands({ "player.setlevel " + std::to_string(g_level) });
        ImGui::SliderInt("XP", &g_xpAmount, 100, 1000000);
        ImGui::SameLine();
        if (ImGui::Button("Add XP")) QueueConsoleCommands({ "player.modav experience " + std::to_string(g_xpAmount) });
        if (ImGui::Button("+10 Perk Points (Unlock Perks)", ImVec2(260, 28)))
            QueueConsoleCommands({ "player.modav perkpoints 10" });

        ImGui::Separator();
        ImGui::Text("Combat Perks & Modifiers:");
        if (ImGui::Checkbox("Infinite Ammo (Ammo Regen)", &g_infAmmoMode))
            QueueConsoleCommands({ "player.setav ammogenerated 1" });
        ImGui::SameLine();
        if (ImGui::Checkbox("One-Hit Kill", &g_oneHitKill))
            QueueConsoleCommands({ "player.setav unarmeddamage " + std::string(g_oneHitKill ? "9999" : "0") });
        if (ImGui::Checkbox("No Fall Damage", &g_noFallDamage))
            QueueConsoleCommands({ std::string("setgs fJumpFallHeightMin ") + (g_noFallDamage ? "99999" : "600") });
        ImGui::SameLine();
        if (ImGui::Checkbox("Always Stealth Boy", &g_stealthAlways))
            QueueConsoleCommands({ "player.setav invisibility " + std::string(g_stealthAlways ? "1" : "0") });

        ImGui::Separator();
        ImGui::Text("Quick Perks:");
        if (ImGui::Button("Bloody Mess")) QueueConsoleCommands({ "player.addperk 0004D88B" });
        ImGui::SameLine();
        if (ImGui::Button("Gun Nut")) QueueConsoleCommands({ "player.addperk 0006BA5E" });
        ImGui::SameLine();
        if (ImGui::Button("Science!")) QueueConsoleCommands({ "player.addperk 0006BA5F" });
        ImGui::SameLine();
        if (ImGui::Button("Local Leader")) QueueConsoleCommands({ "player.addperk 000A6A3F" });
        ImGui::SameLine();
        if (ImGui::Button("Lone Wanderer")) QueueConsoleCommands({ "player.addperk 000A6A40" });
    }

    // ------------------------------------------------------------------ Spawner / Combat Tools
    struct SpawnEntry { const char* name; const char* formId; };
    static const SpawnEntry kCreatures[] = {
        {"Deathclaw", "0001DB4C"}, {"Mirelurk Queen", "0003BA1F"}, {"Behemoth", "000AE01A"},
        {"Sentry Bot", "000EB3B8"}, {"Assaultron", "000EB3B6"}, {"Mr. Handy", "000EB3B3"},
        {"Radscorpion", "000FDD60"}, {"Bloatfly Swarm", "000BC52F"}, {"Feral Ghoul Reaver", "000FE5D3"},
        {"Super Mutant Overlord", "000ED4FB"}, {"Gunner Commander", "00059268"}, {"Raider Boss", "000347E2"}
    };
    static const SpawnEntry kCompanions[] = {
        {"Dogmeat", "0001D162"}, {"Codsworth", "0001CA7D"}, {"Nick Valentine", "00002F1E"},
        {"Piper", "00002F1F"}, {"Preston Garvey", "000A8A4"}, {"Cait", "00027686"}, {"Curie", "00027686"}
    };
    static int g_spawnCount = 1;

    static void DrawSpawnerCombatTab()
    {
        ImGui::SliderInt("Spawn Count", &g_spawnCount, 1, 20);

        ImGui::Text("Enemies & Creatures:");
        int col = 0;
        for (const auto& e : kCreatures)
        {
            if (ImGui::Button(e.name, ImVec2(160, 26)))
                QueueConsoleCommands({ "player.placeatme " + std::string(e.formId) + " " + std::to_string(g_spawnCount) });
            if (++col % 4 != 0) ImGui::SameLine();
        }
        ImGui::NewLine();

        ImGui::Separator();
        ImGui::Text("Companions:");
        col = 0;
        for (const auto& e : kCompanions)
        {
            if (ImGui::Button(e.name, ImVec2(160, 26)))
                QueueConsoleCommands({ "player.placeatme " + std::string(e.formId) + " 1" });
            if (++col % 4 != 0) ImGui::SameLine();
        }
        ImGui::NewLine();

        ImGui::Separator();
        ImGui::Text("Battlefield Tools:");
        if (ImGui::Button("Kill All Hostiles", ImVec2(180, 30))) QueueConsoleCommands({ "killall" });
        ImGui::SameLine();
        if (ImGui::Button("Resurrect Crosshair", ImVec2(180, 30))) QueueConsoleCommands({ "resurrect" });
        ImGui::SameLine();
        if (ImGui::Button("Disable Crosshair NPC", ImVec2(180, 30))) QueueConsoleCommands({ "disable" });
        if (ImGui::Button("Pacify All Nearby", ImVec2(180, 30))) QueueConsoleCommands({ "setav aggression 0" });
        ImGui::SameLine();
        if (ImGui::Button("Unlock Crosshair Door", ImVec2(180, 30))) QueueConsoleCommands({ "unlock" });
        ImGui::SameLine();
        if (ImGui::Button("Toggle Combat AI (tai)", ImVec2(180, 30))) QueueConsoleCommands({ "tai" });
        if (ImGui::Button("Gore Blast: Explode Crosshair", ImVec2(250, 30))) QueueConsoleCommands({ "placeatme 0007F3BC" });
        ImGui::SameLine();
        if (ImGui::Button("Toggle Collision (tcl)", ImVec2(180, 30))) QueueConsoleCommands({ "tcl" });
    }

    // ------------------------------------------------------------------ Gear Loadouts
    static void DrawLoadoutsTab()
    {
        ImGui::Text("One-click Loadouts (adds gear + ammo):");
        if (ImGui::Button("Wasteland Warlord (Gauss + Minigun + Heavy Combat)", ImVec2(-1, 34)))
            QueueConsoleCommands({ "player.additem 000D1EB0 1", "player.additem 0018ABDF 500", "player.additem 0001F669 1",
                                   "player.additem 0001F66C 2000", "player.additem 0011D3C3 1", "player.additem 0011D3C7 1" });
        if (ImGui::Button("Demolition Expert (Fat Man + Missiles + Mini Nukes)", ImVec2(-1, 34)))
            QueueConsoleCommands({ "player.additem 000BD56F 1", "player.additem 000E6B2E 50", "player.additem 0003F6F8 1", "player.additem 000CABA3 50" });
        if (ImGui::Button("Silent Assassin (Deliverer + Stealth Boys + Shishkebab)", ImVec2(-1, 34)))
            QueueConsoleCommands({ "player.additem 000DC8E7 1", "player.additem 0001F276 500", "player.additem 0004F4A6 10", "player.additem 000FA2FB 1" });
        if (ImGui::Button("Chem Dealer Stash (all chems x25)", ImVec2(-1, 34)))
            QueueConsoleCommands({ "player.additem 00023736 25", "player.additem 00023742 25", "player.additem 000366C5 25",
                                   "player.additem 000366C0 25", "player.additem 00033778 25", "player.additem 0003377B 25" });
        if (ImGui::Button("Starter Survival Kit (Stimpaks, RadAway, Ammo, Caps)", ImVec2(-1, 34)))
            QueueConsoleCommands({ "player.additem 00023736 20", "player.additem 00023742 10", "player.additem 0001F66A 300", "player.additem 0000000F 2000" });
        ImGui::Separator();
        if (ImGui::Button("Wipe Player Inventory (Danger)", ImVec2(-1, 30)))
            QueueConsoleCommands({ "player.removeallitems" });
    }

    // ------------------------------------------------------------------ Settings / Hotkeys / About
    static void DrawSettingsTab()
    {
        auto& c = GetConfig();
        ImGui::Checkbox("Pause game while this menu is open", &c.pauseOnMenu);
        ImGui::Checkbox("Show Viewer Discretion warning on startup", &c.showViewerDiscretion);
        ImGui::Separator();
        ImGui::Text("Enable / Disable Modules:");
        ImGui::Checkbox("Gore & Combat Overhaul", &c.enableGoreModule);
        ImGui::Checkbox("Squad & Companion Commander", &c.enableSquadModule);
        ImGui::Checkbox("Wasteland Syndicate Empire", &c.enableSyndicateModule);
        ImGui::Checkbox("Settlements & Economy", &c.enableSettlementModule);
        ImGui::Checkbox("Cheats, Items & Power Armor", &c.enableCheatsModule);
        ImGui::Separator();
        if (ImGui::Button("Save Settings Now", ImVec2(200, 30))) { SaveConfig(); SaveState(); }
        ImGui::SameLine();
        if (ImGui::Button("Re-Apply All Overhauls", ImVec2(200, 30)))
        {
            ApplyGoreAndCombatSettings();
            ApplyEconomyAndSettlementSettings();
        }
        ImGui::Separator();
        ImGui::TextDisabled("FO4 Ultimate Overhaul v1.1.0 by Jordan — F5 toggles this hub.");
        ImGui::TextDisabled("Config: Data\\F4SE\\Plugins\\FO4UltimateOverhaul.json");
    }

    // ------------------------------------------------------------------ Mayhem & World
    static bool g_hudHidden = false;
    static bool g_noNpcCollision = false;
    static float g_gravity = 1.0f;
    static int g_bigExplosion = 1;

    static void DrawMayhemWorldTab()
    {
        ImGui::Text("World Toggles:");
        if (ImGui::Checkbox("Hide HUD (tm)", &g_hudHidden)) QueueConsoleCommands({ "tm" });
        ImGui::SameLine();
        if (ImGui::Button("Take Screenshot")) QueueConsoleCommands({ "screenshot" });
        ImGui::SameLine();
        if (ImGui::Button("Toggle Fog (tfow)")) QueueConsoleCommands({ "tfow" });
        if (ImGui::Button("Toggle Grass (tgrass)")) QueueConsoleCommands({ "tgrass" });
        ImGui::SameLine();
        if (ImGui::Button("Toggle Sky (tsky)")) QueueConsoleCommands({ "tsky" });
        ImGui::SameLine();
        if (ImGui::Button("Toggle Water (twat)")) QueueConsoleCommands({ "twat" });
        ImGui::SameLine();
        if (ImGui::Button("Toggle Wireframe (twf)")) QueueConsoleCommands({ "twf" });

        if (ImGui::SliderFloat("Gravity", &g_gravity, 0.1f, 3.0f, "%.1fx"))
            QueueConsoleCommands({ "setgs fGravityMultiplier " + std::to_string(g_gravity) });

        ImGui::Separator();
        ImGui::Text("Mayhem (Crosshair / Nearby):");
        ImGui::SliderInt("Explosion Count", &g_bigExplosion, 1, 10);
        if (ImGui::Button("Mini Nuke Blast", ImVec2(180, 30)))
            QueueConsoleCommands({ "player.placeatme 000E6B2F " + std::to_string(g_bigExplosion) });
        ImGui::SameLine();
        if (ImGui::Button("Grenade Barrage", ImVec2(180, 30)))
            QueueConsoleCommands({ "player.placeatme 0001E8A9 " + std::to_string(g_bigExplosion * 3) });
        ImGui::SameLine();
        if (ImGui::Button("Lightning/Radstorm Spawn", ImVec2(200, 30)))
            QueueConsoleCommands({ "fw 001C3D5E" });

        if (ImGui::Button("Kill Crosshair NPC", ImVec2(180, 30))) QueueConsoleCommands({ "kill" });
        ImGui::SameLine();
        if (ImGui::Button("Set Crosshair NPC Hostile", ImVec2(200, 30))) QueueConsoleCommands({ "setav aggression 2" });
        ImGui::SameLine();
        if (ImGui::Button("Freeze Crosshair NPC (pause AI)", ImVec2(220, 30))) QueueConsoleCommands({ "setav paralysis 1" });

        ImGui::Separator();
        ImGui::Text("Quick Teleports:");
        if (ImGui::Button("Teleport to Crosshair (moveto player)", ImVec2(260, 28))) QueueConsoleCommands({ "player.moveto player" });
        ImGui::SameLine();
        if (ImGui::Button("Bring Crosshair NPC to Me", ImVec2(220, 28))) QueueConsoleCommands({ "moveto player" });
        ImGui::SameLine();
        if (ImGui::Button("Kill Console Selection (kill)", ImVec2(220, 28))) QueueConsoleCommands({ "kill" });

        ImGui::Separator();
        ImGui::Text("Gore Test Range:");
        if (ImGui::Button("Spawn Raider Target Squad (8)", ImVec2(260, 30)))
            SpawnRivalRaid(0, 8);
        ImGui::SameLine();
        if (ImGui::Button("Spawn Super Mutant Horde (6)", ImVec2(260, 30)))
            SpawnRivalRaid(2, 6);
    }

    // ------------------------------------------------------------------ Quests & Progress
    static void DrawQuestsTab()
    {
        ImGui::Text("Quest Helpers:");
        if (ImGui::Button("Toggle Quest Targets (sqt)", ImVec2(240, 30))) QueueConsoleCommands({ "sqt" });
        ImGui::SameLine();
        if (ImGui::Button("Show Player Position (getpos)", ImVec2(240, 30))) QueueConsoleCommands({ "player.getpos x", "player.getpos y", "player.getpos z" });

        ImGui::Separator();
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.3f, 1.0f), "Danger zone (can break quest progress - save first!):");
        if (ImGui::Button("Complete ALL Quest Objectives", ImVec2(260, 30))) QueueConsoleCommands({ "caqs" });
        ImGui::SameLine();
        if (ImGui::Button("Reset Player Crime/Faction Alarm", ImVec2(260, 30))) QueueConsoleCommands({ "player.paycrimegold 1 1" });

        ImGui::Separator();
        ImGui::Text("Hotkeys (menu closed): F5 = Hub | F6 = Full Heal | F7 = God Mode | F8 = Skip Cutscene");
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
                ApplyVaultStyle();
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
                    ImGui::SetNextWindowSize(ImVec2(700, 560), ImGuiCond_FirstUseEver);
                    if (ImGui::Begin("FO4 ULTIMATE OVERHAUL (F5)", &g_menuOpen))
                    {
                        const auto& c = GetConfig();
                        const auto& st = GetSyndicateState();
                        ImGui::TextColored(ImVec4(0.22f, 0.74f, 0.96f, 1.0f),
                            "%s | %s | Squad: %d/%d | Gore: %s | AI: %s",
                            c.syndicateName.c_str(),
                            GetSyndicateRank(static_cast<int>(st.claimedSettlements.size())),
                            st.squadCount, c.maxSquadSize,
                            c.gorePreset.c_str(), c.aiDifficulty.c_str());
                        ImGui::Separator();

                        if (ImGui::BeginTabBar("##MainTabs"))
                        {
                            if (ImGui::BeginTabItem("Player & Cheats")) { DrawPlayerCheatsTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Character")) { DrawCharacterTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Gore & AI")) { DrawGoreCombatTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Squad")) { DrawSquadTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Syndicate")) { DrawSyndicateTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Spawner")) { DrawSpawnerCombatTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Settlements")) { DrawSettlementsEconomyTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Items & PA")) { DrawItemsPowerArmorTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Loadouts")) { DrawLoadoutsTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Mayhem & World")) { DrawMayhemWorldTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Quests")) { DrawQuestsTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Fast Travel")) { DrawFastTravelTab(); ImGui::EndTabItem(); }
                            if (ImGui::BeginTabItem("Settings")) { DrawSettingsTab(); ImGui::EndTabItem(); }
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
