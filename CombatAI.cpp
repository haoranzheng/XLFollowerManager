#include "CombatAI.h"
#include <SKSE/SKSE.h>
#include <RE/Skyrim.h>
#include <RE/P/ProcessLists.h>
#include <RE/A/Actor.h>
#include <RE/A/AIProcess.h>
#include <RE/H/HighProcessData.h>

namespace logger = SKSE::log;

namespace CombatAI {

    void Manager::Update(RE::Actor* follower, RE::Actor* master, CombatState& state, float dt) {
        if (!follower || !master) return;
        
        state.timeSinceLastSwitch += dt;

        // Auto-switch Logic
        if (state.autoSwitch && state.timeSinceLastSwitch >= state.switchCooldown) {
            DecideMode(follower, state);
        }

        // Apply Combat Style via Graph Variables or AI
        // Instead of Confidence, we use graph variables or direct AI overrides
        // We can also use "SetActorValue(kAggression)" but carefully.
        // Actually, the best way to enforce "Aggressive" without changing AV permanently
        // is to drive the behavior tree.
        
        // Execute Current Mode
        switch (state.currentMode) {
            case TacticalMode::Guardian:
                ExecuteGuardian(follower, master, state, dt);
                break;
            case TacticalMode::Aggressive:
                ExecuteAggressive(follower, state);
                break;
            case TacticalMode::Retreat:
                ExecuteRetreat(follower, master, state);
                break;
        }
    }

    void Manager::DecideMode(RE::Actor* follower, CombatState& state) {
        float healthPct = follower->GetActorValue(RE::ActorValue::kHealth) / follower->GetBaseActorValue(RE::ActorValue::kHealth);
        
        TacticalMode newMode = state.currentMode;

        // Priority 1: Low Health -> Retreat
        if (healthPct < state.params.retreatHealthThreshold) {
            newMode = TacticalMode::Retreat;
        }
        // Priority 2: In Combat?
        else if (follower->IsInCombat()) {
            // If healthy and in combat, go Aggressive
            newMode = TacticalMode::Aggressive;
        } else {
            // Priority 3: No Combat -> Guardian
            newMode = TacticalMode::Guardian;
        }
        
        if (newMode != state.currentMode) {
             state.currentMode = newMode;
             state.timeSinceLastSwitch = 0.0f; // Reset timer
             logger::info("Follower {} switching to {} (HP: {:.2f})", follower->GetName(), (int)newMode, healthPct);
        }
    }

    void Manager::ExecuteGuardian(RE::Actor* follower, RE::Actor* master, CombatState& state, float dt) {
        // Orbit Logic
        state.currentGuardAngle += 0.5f * dt; // Rotate speed
        if (state.currentGuardAngle > 6.283185f) state.currentGuardAngle -= 6.283185f;

        auto masterPos = master->GetPosition();
        RE::NiPoint3 targetPos;
        targetPos.x = masterPos.x + state.params.guardRadius * std::cos(state.currentGuardAngle);
        targetPos.y = masterPos.y + state.params.guardRadius * std::sin(state.currentGuardAngle);
        targetPos.z = masterPos.z;

        // Move there
        MoveTo(follower, targetPos, 1.0f);

        // Enforce Guardian Behavior
        // Remove Confidence modification
        // follower->SetActorValue(RE::ActorValue::kConfidence, 2.0f); 
        
        // If too far from master while fighting, disengage
        if (follower->IsInCombat()) {
            float distToMaster = follower->GetPosition().GetDistance(masterPos);
            if (distToMaster > state.params.guardRadius * 2.0f) {
                 follower->StopCombat();
            }
        }
    }

    void Manager::ExecuteAggressive(RE::Actor* follower, CombatState& state) {
        // Enforce Aggression
        // Remove Confidence modification
        // follower->SetActorValue(RE::ActorValue::kConfidence, 4.0f);
        // Use Aggression AV instead? Or just let them be.
        // follower->SetActorValue(RE::ActorValue::kAggression, 1.0f); // Aggressive

        auto target = follower->GetActorRuntimeData().currentCombatTarget.get().get();
        if (!target) {
            // Find nearest enemy if no current target
            target = FindNearestEnemy(follower, state.params.engagementDist);
            // If we move close to them with Aggression, they should attack naturally.
            if (target) {
                 // Force engage
                 // follower->StartCombat(target); // StartCombat is not exposed directly in CommonLibSSE Actor?
                 // Use AI Process
                 auto currentProcess = follower->GetActorRuntimeData().currentProcess;
                 if (currentProcess) {
                     // We can try to set the combat target
                     // currentProcess->SetCombatTarget(target); // Might be protected/missing
                 }
                 // Alternative: Use native function if available, or just trust the pathing + hostility
                 // For now, let's just make sure they are hostile
                 if (!follower->IsHostileToActor(target)) {
                     // This is tricky without modifying faction/relationship
                 }
            }
        }

        if (target) {
            // Charge!
            MoveTo(follower, target->GetPosition(), state.params.aggressiveSpeedMult);
        }
    }

    void Manager::ExecuteRetreat(RE::Actor* follower, RE::Actor* master, CombatState& state) {
        // Run towards master but keep distance from enemies
        auto masterPos = master->GetPosition();
        MoveTo(follower, masterPos, state.params.retreatSpeedMult);
        
        // Enforce Cowardice - REMOVED Confidence modification
        // follower->SetActorValue(RE::ActorValue::kConfidence, 0.0f); 

        if (follower->IsInCombat()) {
            follower->StopCombat();
            
            // Force flee using AI procedure?
            // Or use "SetActorValue(kAggression, 0)" to reduce hostility?
            // Actually, StopCombat() is often enough if called every frame.
        }
    }

    RE::Actor* Manager::FindNearestEnemy(RE::Actor* center, float radius) {
        RE::Actor* bestTarget = nullptr;
        float bestDistSq = radius * radius;
        auto centerPos = center->GetPosition();

        auto processLists = RE::ProcessLists::GetSingleton();
        if (processLists) {
            for (auto& handle : processLists->highActorHandles) {
                auto actor = handle.get().get();
                if (actor && actor != center && !actor->IsDead() && actor->IsHostileToActor(center)) {
                    float distSq = centerPos.GetSquaredDistance(actor->GetPosition());
                    if (distSq < bestDistSq) {
                        bestDistSq = distSq;
                        bestTarget = actor;
                    }
                }
            }
        }
        return bestTarget;
    }

    void Manager::MoveTo(RE::Actor* actor, const RE::NiPoint3& targetPos, float speedMult) {
        auto currentProcess = actor->GetActorRuntimeData().currentProcess;
        if (currentProcess && currentProcess->high) {
            // Set pathing target
            currentProcess->high->pathingDesiredPosition = targetPos;
            
            // Speed hack (this might not persist, better to use AV)
            // actor->SetActorValue(RE::ActorValue::kSpeedMult, 100.0f * speedMult);
        }
    }
    
    bool Manager::IsInCombat(RE::Actor* actor) {
        return actor->IsInCombat();
    }

}
