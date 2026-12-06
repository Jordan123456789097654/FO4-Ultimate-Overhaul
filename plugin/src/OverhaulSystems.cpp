#include "OverhaulSystems.h"
#include "Config.h"
#include <windows.h>
#include <fstream>
#include <mutex>
#include <deque>
#include <cstdlib>

namespace FO4Overhaul
{
    static std::mutex g_cmdMutex;
    static std::deque<std::vector<std::string>> g_cmdBatches;
    static ULONGLONG g_nextBatchTick = 0;
    static float g_raidTimer = 0.0f;
    static float g_tributeTimer = 0.0f;

    void QueueConsoleCommands(const std::vector<std::string>& cmds)
    {
        if (cmds.empty()) return;
        std::lock_guard<std::mutex> lock(g_cmdMutex);
        g_cmdBatches.push_back(cmds);
    }

    static void SendKey(WORD vk, bool down)
    {
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = vk;
        in.ki.wScan = static_cast<WORD>(MapVirtualKeyA(vk, MAPVK_VK_TO_VSC));
        in.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
        SendInput(1, &in, sizeof(INPUT));
    }

    static void TypeAsciiString(const std::string& s)
    {
        std::vector<INPUT> inputs;
        inputs.reserve(s.size() * 2);
        for (char c : s)
        {
            INPUT down{};
            down.type = INPUT_KEYBOARD;
            down.ki.wScan = static_cast<WORD>(c);
            down.ki.dwFlags = KEYEVENTF_UNICODE;
            inputs.push_back(down);

            INPUT up = down;
            up.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
            inputs.push_back(up);
        }
        if (!inputs.empty())
            SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
    }

    void TickConsoleQueue()
    {
        ULONGLONG now = GetTickCount64();
        if (now < g_nextBatchTick) return;

        std::vector<std::string> batch;
        {
            std::lock_guard<std::mutex> lock(g_cmdMutex);
            if (g_cmdBatches.empty()) return;
            batch = std::move(g_cmdBatches.front());
            g_cmdBatches.pop_front();
        }

        try
        {
            std::ofstream f("fo4uo_cmd.txt", std::ios::trunc);
            for (const auto& cmd : batch)
                f << cmd << "\n";
        }
        catch (...) { return; }

        SendKey(VK_OEM_3, true);
        SendKey(VK_OEM_3, false);
        Sleep(25);
        TypeAsciiString("bat fo4uo_cmd");
        SendKey(VK_RETURN, true);
        SendKey(VK_RETURN, false);
        Sleep(25);
        SendKey(VK_OEM_3, true);
        SendKey(VK_OEM_3, false);

        g_nextBatchTick = now + 180;
    }

    void ApplyGoreAndCombatSettings()
    {
        const auto& c = GetConfig();
        if (!c.enableGoreModule) return;

        std::vector<std::string> cmds;
        int dismemberChance = 50;
        float bloodMult = 2.0f;

        if (c.gorePreset == "Extreme")
        {
            dismemberChance = 100;
            bloodMult = 6.0f;
            cmds.push_back("player.addperk 0004D88B"); // Bloody Mess Rank 1
            cmds.push_back("player.addperk 001D2451"); // Bloody Mess Rank 2
            cmds.push_back("player.addperk 001D2452"); // Bloody Mess Rank 3
        }
        else if (c.gorePreset == "Brutal")
        {
            dismemberChance = 80;
            bloodMult = 3.5f;
            cmds.push_back("player.addperk 0004D88B");
        }

        if (c.boostDismemberment)
            cmds.push_back("setgs iDismemberLimbChance " + std::to_string(dismemberChance));
        if (c.extraBloodSplatter)
        {
            cmds.push_back("setgs fGoreBloodSplatterMult " + std::to_string(bloodMult));
            cmds.push_back("setini \"iMaxDecalsPerFrame:Display\" 512");
            cmds.push_back("setini \"fDecalLifetime:Display\" 180.0");
        }
        if (c.npcBleedOut)
            cmds.push_back("setgs fBleedoutDefault 12.0");

        cmds.push_back("setgs fCombatHitHeadDamageMult " + std::to_string(c.headshotMultiplier));

        if (c.aiDifficulty == "Aggressive")
        {
            cmds.push_back("setgs fCombatFlankDistance 1200");
            cmds.push_back("setgs fCombatCoverSearchDistance 1800");
        }
        else if (c.aiDifficulty == "Hardcore")
        {
            cmds.push_back("setgs fCombatFlankDistance 1600");
            cmds.push_back("setgs fDiffMultByPCToNPC_VH 1.5");
            cmds.push_back("setgs fDiffMultByNPCToPC_VH 2.5");
        }

        QueueConsoleCommands(cmds);
    }

    void ApplyEconomyAndSettlementSettings()
    {
        const auto& c = GetConfig();
        std::vector<std::string> cmds;

        if (c.enableSettlementModule)
        {
            if (c.unlimitedSettlementBudget)
            {
                cmds.push_back("setgs fWorkshopMaxTriangles 9999999");
                cmds.push_back("setgs fWorkshopMaxDraws 9999999");
            }
            if (c.zeroFusionCoreDrain)
                cmds.push_back("setgs fPowerArmorBatteryDrainRate 0.0");
            else
                cmds.push_back("setgs fPowerArmorBatteryDrainRate 0.025");

            float mult = c.economyMultiplier;
            float sell = 0.25f * mult;
            if (sell > 0.95f) sell = 0.95f;
            cmds.push_back("setgs fBarterSellMax " + std::to_string(sell));
        }

        QueueConsoleCommands(cmds);
    }

    void GiveItemById(const std::string& formId, int qty)
    {
        QueueConsoleCommands({ "player.additem " + formId + " " + std::to_string(qty) });
    }

    void SpawnPowerArmorSet(int paIndex, bool addJetpack, bool maxUpgrade, bool addFusionCores)
    {
        const auto& list = GetPowerArmorCatalog();
        if (paIndex < 0 || paIndex >= static_cast<int>(list.size())) return;
        const auto& pa = list[paIndex];

        std::vector<std::string> cmds;
        cmds.push_back("player.placeatme " + std::string(pa.frameFormId) + " 1");
        cmds.push_back("player.additem " + std::string(pa.helmId) + " 1");
        cmds.push_back("player.additem " + std::string(pa.torsoId) + " 1");
        cmds.push_back("player.additem " + std::string(pa.lArmId) + " 1");
        cmds.push_back("player.additem " + std::string(pa.rArmId) + " 1");
        cmds.push_back("player.additem " + std::string(pa.lLegId) + " 1");
        cmds.push_back("player.additem " + std::string(pa.rLegId) + " 1");

        if (addJetpack)
        {
            cmds.push_back("player.additem 00183571 1"); // X-01 Jetpack
            cmds.push_back("player.additem 00183570 1"); // T-60 Jetpack
        }
        if (maxUpgrade)
        {
            cmds.push_back("player.additem 00075FE4 10"); // Fusion Core
            cmds.push_back("player.additem 001EC66A 25"); // Aluminum Shipment
            cmds.push_back("player.additem 001EC66B 25"); // Adhesive Shipment
            cmds.push_back("player.additem 001EC668 25"); // Copper Shipment
        }
        else if (addFusionCores)
        {
            cmds.push_back("player.additem 00075FE4 5");
        }

        QueueConsoleCommands(cmds);
    }

    void SpawnRivalRaid(int factionIndex, int count)
    {
        // 0=Raiders, 1=Gunners, 2=Super Mutants, 3=Synths, 4=Brotherhood, 5=Deathclaws
        const char* formIds[] = {
            "000347E2", // Raider Veteran
            "00059268", // Gunner Commander
            "000ED4FF", // Super Mutant Brute
            "0007072B", // Synth Strider
            "00060553", // BOS Knight
            "0001DB4C"  // Deathclaw
        };
        if (factionIndex < 0 || factionIndex > 5) factionIndex = 0;
        if (count < 1) count = 1;
        if (count > 20) count = 20;
        QueueConsoleCommands({ "player.placeatme " + std::string(formIds[factionIndex]) + " " + std::to_string(count) });
    }

    const char* GetSyndicateRank(int claimedCount)
    {
        if (claimedCount >= 12) return "Apex Wasteland Cartel";
        if (claimedCount >= 7) return "Commonwealth Warlords";
        if (claimedCount >= 3) return "Rising Syndicate";
        return "Street Crew";
    }

    void TickSyndicateTimers(float dt)
    {
        auto& c = GetConfig();
        auto& st = GetSyndicateState();
        if (!c.enableSyndicateModule || st.claimedSettlements.empty()) return;

        g_tributeTimer += dt;
        if (g_tributeTimer >= 120.0f)
        {
            g_tributeTimer = 0.0f;
            int caps = static_cast<int>(st.claimedSettlements.size()) * 175;
            int chems = static_cast<int>(st.claimedSettlements.size()) * 2;
            if (c.autoDepositTribute)
            {
                QueueConsoleCommands({
                    "player.additem 0000000F " + std::to_string(caps),
                    "player.additem 000366C5 " + std::to_string(chems)
                });
            }
            else
            {
                st.stashCaps += caps;
                st.stashChems += chems;
                SaveState();
            }
        }

        if (c.randomFactionRaids)
        {
            g_raidTimer += dt;
            if (g_raidTimer >= 300.0f)
            {
                g_raidTimer = 0.0f;
                SpawnRivalRaid(rand() % 5, 4);
            }
        }
    }

    const std::vector<GameItemEntry>& GetItemCatalog()
    {
        static const std::vector<GameItemEntry> catalog = {
            {"Caps", "0000000F", "Currency"},
            {"Pre-War Money", "00059B02", "Currency"},
            {"Bobby Pin", "0000000A", "Currency"},
            {"Stimpak", "00023736", "Chem"},
            {"RadAway", "00023742", "Chem"},
            {"Rad-X", "00024057", "Chem"},
            {"Psycho", "000366C5", "Chem"},
            {"Jet", "000366C0", "Chem"},
            {"Buffout", "00033778", "Chem"},
            {"Mentats", "0003377B", "Chem"},
            {"Stealth Boy", "0004F4A6", "Chem"},
            {"Nuka-Cola Quantum", "0004835F", "Chem"},
            {"Fusion Core", "00075FE4", "Ammo"},
            {"Mini Nuke", "000E6B2E", "Ammo"},
            {"Missile", "000CABA3", "Ammo"},
            {".45 Round", "0001F66A", "Ammo"},
            {"5.56mm Round", "0001F278", "Ammo"},
            {".308 Round", "0001F66B", "Ammo"},
            {".50 Caliber", "0001F279", "Ammo"},
            {"10mm Round", "0001F276", "Ammo"},
            {"Shotgun Shell", "0001F673", "Ammo"},
            {"Fusion Cell", "000C1897", "Ammo"},
            {"Plasma Cartridge", "0001DBB7", "Ammo"},
            {"2mm Electromagnetic Cartridge", "0018ABDF", "Ammo"},
            {"5mm Round", "0001F66C", "Ammo"},
            {"Fat Man", "000BD56F", "Weapon"},
            {"Gauss Rifle", "000D1EB0", "Weapon"},
            {"Combat Rifle", "000DF42E", "Weapon"},
            {"Assault Rifle", "0000463F", "Weapon"},
            {"Combat Shotgun", "0014831C", "Weapon"},
            {"Minigun", "0001F669", "Weapon"},
            {"Gatling Laser", "000E27BC", "Weapon"},
            {"Missile Launcher", "0003F6F8", "Weapon"},
            {"Railway Rifle", "000FE268", "Weapon"},
            {"Cryolator", "00171B2B", "Weapon"},
            {"Broadsider", "000FD11B", "Weapon"},
            {"Alien Blaster", "000FF995", "Weapon"},
            {"Deliverer (10mm Silenced)", "000DC8E7", "Weapon"},
            {"Spray n' Pray (Explosive SMG)", "000E8D78", "Weapon"},
            {"Super Sledge", "000FF964", "Weapon"},
            {"Shishkebab", "000FA2FB", "Weapon"},
            {"Heavy Combat Chest", "0011D3C3", "Armor"},
            {"Heavy Combat Helmet", "0011D3C7", "Armor"},
            {"Shipment: Steel (100)", "001EC66E", "Junk"},
            {"Shipment: Wood (100)", "001EC66F", "Junk"},
            {"Shipment: Concrete (100)", "001EC66C", "Junk"},
            {"Shipment: Copper (25)", "001EC668", "Junk"},
            {"Shipment: Aluminum (50)", "001EC66A", "Junk"},
            {"Shipment: Adhesive (25)", "001EC66B", "Junk"},
            {"Shipment: Nuclear Material (25)", "001EC671", "Junk"},
            {"Shipment: Screws (25)", "001EC665", "Junk"},
            {"Shipment: Springs (25)", "001EC669", "Junk"},
            {"Shipment: Circuitry (25)", "001EC66D", "Junk"}
        };
        return catalog;
    }

    const std::vector<LegendaryEntry>& GetLegendaryCatalog()
    {
        static const std::vector<LegendaryEntry> leg = {
            {"Two-Shot (Shoots extra projectile)", "001CC2AD", "Weapon"},
            {"Explosive (Bullets explode for +15 AoE)", "001E73BD", "Weapon"},
            {"Wounding (25 bleed damage)", "001E7C20", "Weapon"},
            {"Instigating (2x damage on full HP)", "001F04B8", "Weapon"},
            {"Furious (Increased damage per hit)", "001EF481", "Weapon"},
            {"Never Ending (Unlimited ammo cap)", "001CC2AC", "Weapon"}
        };
        return leg;
    }

    const std::vector<LocationEntry>& GetLocationCatalog()
    {
        static const std::vector<LocationEntry> locs = {
            {"Sanctuary Hills", "SanctuaryExt"},
            {"Red Rocket Truck Stop", "RedRocketExt"},
            {"Abernathy Farm", "AbernathyFarmExt"},
            {"Concord", "ConcordExt"},
            {"Lexington", "LexingtonExt"},
            {"Starlight Drive-In", "StarlightDriveInExt"},
            {"Diamond City Market", "DiamondCityExt"},
            {"Goodneighbor", "GoodneighborExt"},
            {"The Castle", "TheCastleExt"},
            {"Bunker Hill", "BunkerHillExt"},
            {"Hangman's Alley", "HangmansAlleyExt"},
            {"Spectacle Island", "SpectacleIslandExt"},
            {"Vault 111", "Vault111Ext"},
            {"Vault 81", "Vault81Ext"},
            {"The Prydwen (Boston Airport)", "BostonAirportExt"},
            {"The Institute", "InstituteConcourse"},
            {"Railroad HQ", "RailroadHQ01"},
            {"Glowing Sea (Crater of Atom)", "CraterOfAtomExt"},
            {"Quincy Ruins", "QuincyRuinsExt"},
            {"Gunners Plaza", "GunnersPlazaExt"},
            {"Corvega Assembly Plant", "CorvegaAssemblyPlantExt"},
            {"Dunwich Borers", "DunwichBorersExt"}
        };
        return locs;
    }

    const std::vector<PowerArmorEntry>& GetPowerArmorCatalog()
    {
        static const std::vector<PowerArmorEntry> pas = {
            {"T-45 Power Armor", "0002079E", "00154AC5", "00154AC8", "00154AC3", "00154AC4", "00154AC6", "00154AC7"},
            {"T-51 Power Armor", "0002079E", "00140C4E", "00140C51", "00140C4C", "00140C4D", "00140C4F", "00140C50"},
            {"T-60 Power Armor", "0002079E", "00140C4A", "00140C42", "00140C3D", "00140C45", "00140C49", "00140C3F"},
            {"X-01 Power Armor", "0002079E", "00154ABF", "00154AC2", "00154ABD", "00154ABE", "00154AC0", "00154AC1"},
            {"Raider Power Armor", "0002079E", "00140C54", "00140C57", "00140C52", "00140C53", "00140C55", "00140C56"}
        };
        return pas;
    }

    const std::vector<const char*>& GetSettlementNames()
    {
        static const std::vector<const char*> settlements = {
            "Sanctuary Hills", "Red Rocket", "Abernathy Farm", "Starlight Drive-In",
            "Tenpines Bluff", "Greentop Nursery", "The Slog", "Finch Farm",
            "County Crossing", "Taffington Boathouse", "Hangman's Alley",
            "Jamaica Plain", "The Castle", "Spectacle Island", "Bunker Hill"
        };
        return settlements;
    }
}
