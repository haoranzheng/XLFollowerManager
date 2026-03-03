#pragma once
#include <RE/Skyrim.h>
#include <mutex>
#include <unordered_map>

class FollowerMovementManager {
public:
    static FollowerMovementManager* GetSingleton();

    void Update(RE::Actor* actor, float delta);
    
    // Register/Unregister followers
    void RegisterFollower(RE::Actor* actor);
    void UnregisterFollower(RE::Actor* actor);
    bool IsManaged(RE::Actor* actor);

    // Debug
    void DrawDebugOverlay();

    // Load Game Handler
    void DiscoverExistingFollowers();
    
    // Delayed Init
    // void UpdateDelayedInit(float delta); // Deprecated
    // void QueueDiscovery() { _pendingDiscovery = true; _discoveryTimer = 0.0f; } // Deprecated
    
    // Global Discovery Flag
    bool g_NeedsDiscovery = false;
    void SetNeedsDiscovery(bool val) { g_NeedsDiscovery = val; }
    bool GetNeedsDiscovery() const { return g_NeedsDiscovery; }

private:
    enum class CombatStyle {
        kMelee,
        kRanged,
        kMagic
    };

    struct ActorState {
        RE::BSPointerHandle<RE::Actor> actorHandle;
        
        // Movement State
        RE::NiPoint3 desiredVelocity;
        float targetSpeed = 0.0f;
        float currentSpeed = 0.0f;
        
        // Logic throttling
        float timeSinceLastLogicUpdate = 0.0f;
        
        // Avoidance
        bool isAvoiding = false;
        RE::NiPoint3 avoidanceVector;
        float avoidanceCooldown = 0.0f;
        
        // Anti-Stuck
        RE::NiPoint3 lastPosition;
        float stuckTimer = 0.0f;
        
        // Collision State
        bool collisionDisabled = false;
        
        // Sprinting State
        float sprintCooldown = 0.0f;
        
        // Custom Sprinting State (Edge Trigger)
        bool isCustomSprinting = false;

        // Combat Style Cache
        CombatStyle currentCombatStyle = CombatStyle::kMelee;
        float combatStyleCheckTimer = 0.0f;
    };

    // Step 1: Hysteresis Map Definition
    struct FollowerCombatState {
        bool isKiting = false;
        bool isApproaching = false;
    };

    std::mutex _lock;
    std::unordered_map<RE::FormID, ActorState> _states;
    std::unordered_map<RE::FormID, FollowerCombatState> m_combatStates;
    
    // Delayed Init State
    bool _pendingDiscovery = false;
    float _discoveryTimer = 0.0f;

    void ProcessLogic(RE::Actor* actor, ActorState& state, float delta);
    void ApplyMovement(RE::Actor* actor, ActorState& state, float delta);
    
    // Specific Logics
    void UpdateFormationMovement(RE::Actor* actor, ActorState& state);
    void UpdateAvoidance(RE::Actor* actor, ActorState& state);
    void UpdateCombatSteering(RE::Actor* actor, ActorState& state, float delta);
    void UpdateSprinting(RE::Actor* actor, ActorState& state, float delta);
    
    // Force Sprint Helper
    void ForceSprint(RE::Actor* actor, bool enable);

    // Debug
    // void DrawDebugOverlay();
    
    // Logging Counter
    int _updateLogCounter = 0;

    // Utilities
    RE::NiPoint3 GetPlayerVelocity();
    bool Raycast(RE::Actor* source, const RE::NiPoint3& start, const RE::NiPoint3& end, RE::NiPoint3& hitPos);
    RE::NiPoint3 GetFormationOffset(int index, float playerAngle);
    int GetFollowerIndex(RE::Actor* actor);
    
    // Collision & Stuck
    void UpdateCollision(RE::Actor* actor, ActorState& state);
    void UpdateStuckCheck(RE::Actor* actor, ActorState& state, float delta);
    void SetCollision(RE::Actor* actor, bool enable);
    
    // Combat Distribution
    bool IsTargetedByOtherFollower(RE::Actor* enemy, RE::Actor* me);
    RE::NiPoint3 GetCircleSlot(RE::Actor* target, int index, int totalAttackers);

    CombatStyle GetDynamicCombatStyle(RE::Actor* actor, ActorState& state, float delta);

    // Bottom-level Physics Injection (Ported from Enhanced Combat AI)
    void ApplyVelocityOverride(RE::Actor* a_actor, const RE::NiPoint3& a_worldDir, float a_speedScale, bool a_isKiting = false);
    void SafeApplyHavokVelocity(RE::Actor* a_actor, const RE::NiPoint3& a_velocity);
};
