#pragma once
#include <string>
#include <vector>
#include <fstream>
#include <filesystem>
#include <nlohmann/json.hpp>

namespace FO4Overhaul
{
    struct OverhaulConfig
    {
        std::string menuKey = "F5";
        bool pauseOnMenu = true;
        bool showViewerDiscretion = true;

        // Gore & Combat
        std::string gorePreset = "Extreme"; // Vanilla, Brutal, Extreme
        bool boostDismemberment = true;
        bool extraBloodSplatter = true;
        bool bloodyMessExplosions = true;
        bool npcBleedOut = true;
        std::string aiDifficulty = "Aggressive"; // Vanilla, Aggressive, Hardcore
        float headshotMultiplier = 2.0f;

        // Squad Commander
        int maxSquadSize = 10;
        bool squadEssential = true;

        // Wasteland Syndicate
        std::string syndicateName = "Commonwealth Syndicate";
        std::string syndicateStyle = "Raiders"; // Raiders, Gunners, Minutemen
        bool autoDepositTribute = true;
        bool randomFactionRaids = true;
        bool rivalsRecaptureSettlements = true;

        // Settlements & Economy
        bool unlimitedSettlementBudget = true;
        bool zeroFusionCoreDrain = true;
        float economyMultiplier = 2.5f;

        // Modules
        bool enableGoreModule = true;
        bool enableSquadModule = true;
        bool enableSyndicateModule = true;
        bool enableSettlementModule = true;
        bool enableCheatsModule = true;
    };

    struct SyndicateState
    {
        std::vector<std::string> claimedSettlements;
        int stashCaps = 0;
        int stashChems = 0;
        int totalKills = 0;
        int activeContractType = -1; // 0=Smuggling, 1=Bounty, 2=Supply Drop
        std::string activeContractDesc;
        int activeContractReward = 0;
        int squadCount = 0;
    };

    inline OverhaulConfig& GetConfig()
    {
        static OverhaulConfig cfg;
        return cfg;
    }

    inline SyndicateState& GetSyndicateState()
    {
        static SyndicateState st;
        return st;
    }

    inline std::string GetPluginDir()
    {
        return "Data\\F4SE\\Plugins";
    }

    inline void LoadConfig()
    {
        try
        {
            std::string path = GetPluginDir() + "\\FO4UltimateOverhaul.json";
            if (!std::filesystem::exists(path)) return;
            std::ifstream f(path);
            nlohmann::json j;
            f >> j;
            auto& c = GetConfig();
            if (j.contains("pauseOnMenu")) c.pauseOnMenu = j["pauseOnMenu"];
            if (j.contains("showViewerDiscretion")) c.showViewerDiscretion = j["showViewerDiscretion"];
            if (j.contains("gorePreset")) c.gorePreset = j["gorePreset"];
            if (j.contains("boostDismemberment")) c.boostDismemberment = j["boostDismemberment"];
            if (j.contains("extraBloodSplatter")) c.extraBloodSplatter = j["extraBloodSplatter"];
            if (j.contains("bloodyMessExplosions")) c.bloodyMessExplosions = j["bloodyMessExplosions"];
            if (j.contains("npcBleedOut")) c.npcBleedOut = j["npcBleedOut"];
            if (j.contains("aiDifficulty")) c.aiDifficulty = j["aiDifficulty"];
            if (j.contains("headshotMultiplier")) c.headshotMultiplier = j["headshotMultiplier"];
            if (j.contains("maxSquadSize")) c.maxSquadSize = j["maxSquadSize"];
            if (j.contains("squadEssential")) c.squadEssential = j["squadEssential"];
            if (j.contains("syndicateName")) c.syndicateName = j["syndicateName"];
            if (j.contains("syndicateStyle")) c.syndicateStyle = j["syndicateStyle"];
            if (j.contains("autoDepositTribute")) c.autoDepositTribute = j["autoDepositTribute"];
            if (j.contains("randomFactionRaids")) c.randomFactionRaids = j["randomFactionRaids"];
            if (j.contains("rivalsRecaptureSettlements")) c.rivalsRecaptureSettlements = j["rivalsRecaptureSettlements"];
            if (j.contains("unlimitedSettlementBudget")) c.unlimitedSettlementBudget = j["unlimitedSettlementBudget"];
            if (j.contains("zeroFusionCoreDrain")) c.zeroFusionCoreDrain = j["zeroFusionCoreDrain"];
            if (j.contains("economyMultiplier")) c.economyMultiplier = j["economyMultiplier"];
            if (j.contains("enableGoreModule")) c.enableGoreModule = j["enableGoreModule"];
            if (j.contains("enableSquadModule")) c.enableSquadModule = j["enableSquadModule"];
            if (j.contains("enableSyndicateModule")) c.enableSyndicateModule = j["enableSyndicateModule"];
            if (j.contains("enableSettlementModule")) c.enableSettlementModule = j["enableSettlementModule"];
            if (j.contains("enableCheatsModule")) c.enableCheatsModule = j["enableCheatsModule"];
        }
        catch (...) {}
    }

    inline void SaveState()
    {
        try
        {
            std::filesystem::create_directories(GetPluginDir());
            auto& st = GetSyndicateState();
            nlohmann::json j = {
                {"claimedSettlements", st.claimedSettlements},
                {"stashCaps", st.stashCaps},
                {"stashChems", st.stashChems},
                {"totalKills", st.totalKills},
                {"squadCount", st.squadCount},
                {"activeContractType", st.activeContractType},
                {"activeContractDesc", st.activeContractDesc},
                {"activeContractReward", st.activeContractReward}
            };
            std::ofstream f(GetPluginDir() + "\\FO4UltimateOverhaul_save.json");
            f << j.dump(2);
        }
        catch (...) {}
    }

    inline void LoadState()
    {
        try
        {
            std::string path = GetPluginDir() + "\\FO4UltimateOverhaul_save.json";
            if (!std::filesystem::exists(path)) return;
            std::ifstream f(path);
            nlohmann::json j;
            f >> j;
            auto& st = GetSyndicateState();
            if (j.contains("claimedSettlements")) st.claimedSettlements = j["claimedSettlements"].get<std::vector<std::string>>();
            if (j.contains("stashCaps")) st.stashCaps = j["stashCaps"];
            if (j.contains("stashChems")) st.stashChems = j["stashChems"];
            if (j.contains("totalKills")) st.totalKills = j["totalKills"];
            if (j.contains("squadCount")) st.squadCount = j["squadCount"];
            if (j.contains("activeContractType")) st.activeContractType = j["activeContractType"];
            if (j.contains("activeContractDesc")) st.activeContractDesc = j["activeContractDesc"];
            if (j.contains("activeContractReward")) st.activeContractReward = j["activeContractReward"];
        }
        catch (...) {}
    }

    inline void SaveConfig()
    {
        try
        {
            std::filesystem::create_directories(GetPluginDir());
            auto& c = GetConfig();
            nlohmann::json j = {
                {"menuKey", c.menuKey},
                {"pauseOnMenu", c.pauseOnMenu},
                {"showViewerDiscretion", c.showViewerDiscretion},
                {"gorePreset", c.gorePreset},
                {"boostDismemberment", c.boostDismemberment},
                {"extraBloodSplatter", c.extraBloodSplatter},
                {"bloodyMessExplosions", c.bloodyMessExplosions},
                {"npcBleedOut", c.npcBleedOut},
                {"aiDifficulty", c.aiDifficulty},
                {"headshotMultiplier", c.headshotMultiplier},
                {"maxSquadSize", c.maxSquadSize},
                {"squadEssential", c.squadEssential},
                {"syndicateName", c.syndicateName},
                {"syndicateStyle", c.syndicateStyle},
                {"autoDepositTribute", c.autoDepositTribute},
                {"randomFactionRaids", c.randomFactionRaids},
                {"rivalsRecaptureSettlements", c.rivalsRecaptureSettlements},
                {"unlimitedSettlementBudget", c.unlimitedSettlementBudget},
                {"zeroFusionCoreDrain", c.zeroFusionCoreDrain},
                {"economyMultiplier", c.economyMultiplier},
                {"enableGoreModule", c.enableGoreModule},
                {"enableSquadModule", c.enableSquadModule},
                {"enableSyndicateModule", c.enableSyndicateModule},
                {"enableSettlementModule", c.enableSettlementModule},
                {"enableCheatsModule", c.enableCheatsModule}
            };
            std::ofstream f(GetPluginDir() + "\\FO4UltimateOverhaul.json");
            f << j.dump(2);
        }
        catch (...) {}
    }
}
