#pragma once

#include <SKSE/SKSE.h>
#include <RE/Skyrim.h>

#include <vector>
#include <mutex>
#include <string>
#include <cstdint>
#include <format>

// Use CommonLibSSE Logger
namespace logger = SKSE::log;

#include "CombatAI.h"

// Follower State Enum
enum class FollowState : int {
    Dismissed = 0,
    Following = 1,
    Waiting = 2,
    Guarding = 3,
    Patrolling = 4
};

// Follower Data Structure
struct FollowerData {
    RE::FormID formID;
    std::string name;
    std::uint16_t level;
    std::string location;
    
    // New Combat AI State
    CombatAI::CombatState combatState;
    
    FollowState followState;
    float health;
    float maxHealth;
    bool isDead; // Dead status

    // Constructor
    FollowerData(RE::FormID id, const std::string& n) : 
        formID(id), name(n), 
        level(1), location("Unknown"),
        followState(FollowState::Following),
        health(100.0f), maxHealth(100.0f),
        isDead(false) 
    {
        // Default to Guardian mode
        combatState.currentMode = CombatAI::TacticalMode::Guardian;
    }

    bool operator==(const FollowerData& other) const {
        return formID == other.formID;
    }
};

class FollowerManager {
public:
    static constexpr int MAX_FOLLOWERS = 10;

    static FollowerManager* GetSingleton();

    // Initialization
    void Init();

    // Add/Remove Follower
    bool AddFollower(RE::Actor* actor);
    bool RemoveFollower(RE::Actor* actor);
    bool HasFollower(RE::Actor* actor);

    // State Management
    void SetTacticalMode(RE::FormID formID, CombatAI::TacticalMode mode);
    void SetAutoSwitch(RE::FormID formID, bool enable);
    void SetFollowState(RE::FormID formID, FollowState state);
    
    // Get Data
    std::vector<FollowerData>& GetFollowersData();

    // Update Logic (Called periodically)
    void Update();
    
    // Render UI (Called by SKSE Menu Framework)
    void DrawUI();

    // Scan for existing followers
    void ScanForFollowers();

private:
    FollowerManager() = default;
    ~FollowerManager() = default;
    FollowerManager(const FollowerManager&) = delete;

    FollowerManager& operator=(const FollowerManager&) = delete;

    // Internal Helpers
    void SetTeammate(RE::Actor* actor, bool isTeammate);
    void SetFactionRank(RE::Actor* actor, RE::TESFaction* faction, std::int32_t rank);

    std::vector<FollowerData> _followers;
    std::mutex _lock;
    
    // Common FormIDs (Skyrim.esm)
    const RE::FormID _currentFollowerFactionID = 0x0005C84E; 
    const RE::FormID _potentialFollowerFactionID = 0x0005C84D; 
};
