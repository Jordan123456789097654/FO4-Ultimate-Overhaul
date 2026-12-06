#pragma once
#include <string>
#include <vector>

namespace FO4Overhaul
{
    struct GameItemEntry
    {
        const char* name;
        const char* formId;
        const char* category; // Currency, Weapon, Armor, Ammo, Chem, Junk
    };

    struct LegendaryEntry
    {
        const char* name;
        const char* omodId;
        const char* desc;
    };

    struct LocationEntry
    {
        const char* name;
        const char* cellId;
    };

    struct PowerArmorEntry
    {
        const char* name;
        const char* frameFormId;
        const char* helmId;
        const char* torsoId;
        const char* lArmId;
        const char* rArmId;
        const char* lLegId;
        const char* rLegId;
    };

    void QueueConsoleCommands(const std::vector<std::string>& cmds);
    void TickConsoleQueue();

    void ApplyGoreAndCombatSettings();
    void ApplyEconomyAndSettlementSettings();
    void SpawnPowerArmorSet(int paIndex, bool addJetpack, bool maxUpgrade, bool addFusionCores);
    void GiveItemById(const std::string& formId, int qty);
    void SpawnRivalRaid(int factionIndex, int count = 4);
    void TickSyndicateTimers(float dt);
    const char* GetSyndicateRank(int claimedCount);

    const std::vector<GameItemEntry>& GetItemCatalog();
    const std::vector<LegendaryEntry>& GetLegendaryCatalog();
    const std::vector<LocationEntry>& GetLocationCatalog();
    const std::vector<PowerArmorEntry>& GetPowerArmorCatalog();
    const std::vector<const char*>& GetSettlementNames();
}
