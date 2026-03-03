#pragma once

#include <RE/Skyrim.h>
#include <vector>
#include <cmath>
#include <algorithm>

namespace CombatAI {

    enum class TacticalMode {
        Guardian,   // Protect master, stay close
        Aggressive, // Seek and destroy
        Retreat     // Flee from danger
    };

    struct CombatParams {
        float moveSpeedMult = 1.0f;
        float engagementDist = 1000.0f; // Distance to search/engage enemies
        float retreatHealthThreshold = 0.2f; // Retreat if HP < 20%
        float guardRadius = 300.0f;    // Orbit radius
        float aggressiveSpeedMult = 1.5f;
        float retreatSpeedMult = 1.2f;
    };

    struct CombatState {
        TacticalMode currentMode = TacticalMode::Guardian;
        float timeSinceLastSwitch = 0.0f; // Track time properly
        float switchCooldown = 5.0f; // Seconds
        bool autoSwitch = true;
        CombatParams params;
        
        // Runtime data
        float currentGuardAngle = 0.0f; // For orbiting
        bool isForcedFleeing = false;
    };

    class Manager {
    public:
        static void Update(RE::Actor* follower, RE::Actor* master, CombatState& state, float dt);
        
        // Helper to check state
        static bool IsFleeing(const CombatState& state) { return state.currentMode == TacticalMode::Retreat; }

    private:
        static void DecideMode(RE::Actor* follower, CombatState& state);
        
        static void ExecuteGuardian(RE::Actor* follower, RE::Actor* master, CombatState& state, float dt);
        static void ExecuteAggressive(RE::Actor* follower, CombatState& state);
        static void ExecuteRetreat(RE::Actor* follower, RE::Actor* master, CombatState& state);

        static RE::Actor* FindNearestEnemy(RE::Actor* center, float radius);
        static void MoveTo(RE::Actor* actor, const RE::NiPoint3& targetPos, float speedMult);
        static bool IsInCombat(RE::Actor* actor);
    };

}
