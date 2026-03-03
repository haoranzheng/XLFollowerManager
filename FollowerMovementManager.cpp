#include "MultiFollowerManager.h"
#include "FollowerMovementManager.h"
#include <RE/Skyrim.h>
#include <RE/H/hkpWorldRayCastInput.h>
#include <RE/H/hkpWorldRayCastOutput.h>
#include <RE/H/hkpWorld.h>
#include <RE/H/hkVector4.h>
#include <algorithm>
#include <cmath>
#include "Logger.h" // Add this

namespace logger = SKSE::log;

FollowerMovementManager* FollowerMovementManager::GetSingleton() {
    static FollowerMovementManager instance;
    return &instance;
}

void FollowerMovementManager::RegisterFollower(RE::Actor* actor) {
    if (!actor) return;
    std::lock_guard<std::mutex> lock(_lock);
    if (_states.find(actor->GetFormID()) == _states.end()) {
        ActorState state;
        state.actorHandle = actor;
        _states[actor->GetFormID()] = state;
        logger::info("Registered follower for movement management: {}", actor->GetName());
    }
}

void FollowerMovementManager::UnregisterFollower(RE::Actor* actor) {
    if (!actor) return;
    std::lock_guard<std::mutex> lock(_lock);
    _states.erase(actor->GetFormID());
    m_combatStates.erase(actor->GetFormID());
}

bool FollowerMovementManager::IsManaged(RE::Actor* actor) {
    if (!actor) return false;
    std::lock_guard<std::mutex> lock(_lock);
    return _states.contains(actor->GetFormID());
}

void FollowerMovementManager::Update(RE::Actor* actor, float delta) {
    // 1. 有效性检查
    if (!actor) return;
    
    // 2. 初始化检查
    if (actor->IsDisabled() || !actor->Is3DLoaded() || actor->IsDeleted()) return;

    // 3. 玩家状态
    auto player = RE::PlayerCharacter::GetSingleton();
    if (!player) return;

    // Deep Debug Logging (Conditional)
    if (_updateLogCounter % 500 == 0) {
        DEBUG("Actor State Summary: {} (ID: {:08X})", actor->GetName(), actor->GetFormID());
        // DEBUG("  Pos: ({:.1f}, {:.1f}, {:.1f})", actor->GetPosition().x, actor->GetPosition().y, actor->GetPosition().z);
        // DEBUG("  SpeedMult: {:.1f}", actor->GetActorValue(RE::ActorValue::kSpeedMult));
        // DEBUG("  Sprinting: {}", actor->IsSprinting() ? "YES" : "NO");
    }
    
    if (actor->IsPlayerRef()) {
        // Reset counter every 500 frames (approx 8 seconds at 60fps)
        _updateLogCounter++;
        if (_updateLogCounter > 10000) _updateLogCounter = 0;
        return;
    }

    // 严格检查是否受管辖，避免操作非注册随从
    if (!IsManaged(actor)) return;

    // Entering Hook Debug
    // DEBUG("Update Hook Called for Actor: {}", actor->GetName());

    ActorState* state = nullptr;
    {
        std::lock_guard<std::mutex> lock(_lock);
        auto it = _states.find(actor->GetFormID());
        if (it != _states.end()) {
            state = &it->second;
        }
    }

    if (!state) return;

    // Throttling Logic
    state->timeSinceLastLogicUpdate += delta;
    if (state->timeSinceLastLogicUpdate >= 0.1f) {
        ProcessLogic(actor, *state, state->timeSinceLastLogicUpdate);
        state->timeSinceLastLogicUpdate = 0.0f;
    }

    // Apply Movement (Every Frame for smoothness)
    ApplyMovement(actor, *state, delta);
}

void FollowerMovementManager::ProcessLogic(RE::Actor* actor, ActorState& state, float delta) {
    if (actor->IsDead() || actor->IsDisabled()) return;

    if (actor->IsInCombat()) {
        UpdateCombatSteering(actor, state, delta);
    } else {
        UpdateFormationMovement(actor, state);
        UpdateAvoidance(actor, state);
    }
    
    // Always check Collision & Stuck
    UpdateCollision(actor, state);
    UpdateStuckCheck(actor, state, delta);

    // Sprinting Logic (User Request)
    // DEBUG("Attempting to Force Sprint check...");
    UpdateSprinting(actor, state, delta);
}

void FollowerMovementManager::ForceSprint(RE::Actor* actor, bool enable) {
    if (!actor) return;
    
    // 1. 获取状态控制：使用 RE::ActorState 的位域
    // CommonLibSSE-NG 中 actor->actorState1 是 ActorState 的一部分
    // 强制标志位：防止其他系统重置
    actor->actorState1.sprinting = enable ? 1 : 0;
    
    // 触发动画：为了防止只滑行没动作
    // 注意：动画图事件比较昂贵，不应该每帧都发，通常需要节流
    // 这里仅作为状态切换的helper，调用者负责节流
    if (enable) {
        actor->NotifyAnimationGraph("sprintStart");
    } else {
        actor->NotifyAnimationGraph("sprintStop");
    }
}

#include <imgui.h>

void FollowerMovementManager::DiscoverExistingFollowers() {
    logger::info("[info] Discovery Function Entered."); // Start Log

    // 强制清理现有列表，防止重复注册
    {
        std::lock_guard<std::mutex> lock(_lock);
        _states.clear();
        m_combatStates.clear();
    }
    
    auto processLists = RE::ProcessLists::GetSingleton();
    if (!processLists) {
        logger::error("ProcessLists is NULL!");
        return;
    }

    logger::info("Discovering existing followers from Active Actors...");
    int count = 0;

    // 1. 获取 CurrentFollowerFaction (FormID: 0x0005C84E)
    auto currentFollowerFaction = RE::TESForm::LookupByID<RE::TESFaction>(0x0005C84E);

    // 3. 遍历全局活跃 Actor 列表
    for (auto& handle : processLists->highActorHandles) {
        auto actor = handle.get().get();
        if (!actor || actor->IsPlayerRef()) continue;
        
        bool isTarget = false;

        // 判定条件 A: CurrentFollowerFaction + Level > 0
        if (currentFollowerFaction && actor->IsInFaction(currentFollowerFaction)) {
            if (actor->GetLevel() > 0) {
                isTarget = true;
            }
        }
        
        // 判定条件 D: 兜底检查 IsPlayerTeammate()，这是最准确的随从判断
        if (actor->IsPlayerTeammate()) {
            isTarget = true;
        }

        if (isTarget) {
            RegisterFollower(actor);
            count++;
        }
    }
    
    logger::info("[info] Discovery Finished. Found {} followers.", count); // End Log
}

void FollowerMovementManager::DrawDebugOverlay() {
    if (ImGui::Begin("Follower Manager Debug", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        std::lock_guard<std::mutex> lock(_lock); // Move lock to cover size check
        ImGui::Text("Managed Followers: %d", _states.size());
        ImGui::Separator();
        
        auto player = RE::PlayerCharacter::GetSingleton();
        RE::NiPoint3 playerPos = player ? player->GetPosition() : RE::NiPoint3();

        // std::lock_guard<std::mutex> lock(_lock); // Removed inner lock
        for (auto& [id, state] : _states) {
            auto actor = state.actorHandle.get().get();
            if (actor) {
                float dist = actor->GetPosition().GetDistance(playerPos);
                bool sprinting = actor->IsSprinting();
                float speed = actor->GetActorValue(RE::ActorValue::kSpeedMult);
                
                ImGui::PushID((int)id); // Use int cast for PushID to avoid collision/type issues
                ImGui::Text("%s (ID: %08X)", actor->GetName(), id);
                ImGui::Indent();
                ImGui::Text("Distance: %.1f", dist);
                ImGui::Text("Sprinting: %s", sprinting ? "YES" : "NO");
                ImGui::Text("Target Speed: %.2fx (Current: %.2fx)", state.targetSpeed, speed/100.0f);
                if (state.sprintCooldown > 0.0f) {
                    ImGui::TextColored(ImVec4(1, 0.5, 0, 1), "Cooldown: %.1fs", state.sprintCooldown);
                }
                
                // Debug Combat Style
                const char* styleName = "Unknown";
                switch (state.currentCombatStyle) {
                    case CombatStyle::kMelee: styleName = "Melee"; break;
                    case CombatStyle::kRanged: styleName = "Ranged"; break;
                    case CombatStyle::kMagic: styleName = "Magic"; break;
                }
                ImGui::Text("Combat Style: %s", styleName);

                ImGui::Unindent();
                ImGui::Separator();
                ImGui::PopID();
            }
        }
    }
    ImGui::End();
}

void FollowerMovementManager::UpdateSprinting(RE::Actor* actor, ActorState& state, float delta) {
    if (actor->IsInCombat()) return;

    // --- Safety Checks (Animation State Lock) ---
    if (!actor || actor->IsDisabled() || actor->IsDead()) return;
    if (actor->IsGhost()) return; 
    if (actor->IsSwimming() || actor->IsFlying() || actor->IsOnMount()) return;

    auto charController = actor->GetCharController();
    if (!charController) return;

    // --- Frequency Throttling ---
    if (state.sprintCooldown > 0.0f) {
        state.sprintCooldown -= delta;
    }

    auto player = RE::PlayerCharacter::GetSingleton();
    if (!player) return;

    float dist = actor->GetPosition().GetDistance(player->GetPosition());
    bool isFollowerSprinting = actor->IsSprinting(); 
    bool isPlayerSprinting = player->IsSprinting();  
    float stamina = actor->GetActorValue(RE::ActorValue::kStamina);
    bool playerMoving = player->IsMoving();

    bool shouldSprint = false;
    float dynamicSpeed = 1.0f;

    // --- 1. Behavior Mimicry & Immediate Response ---
    if (isPlayerSprinting) {
        if (dist > 200.0f || isFollowerSprinting) {
            shouldSprint = true;
            
            // Speed Correction Logic
            float targetDist = 105.0f; 
            float error = dist - targetDist;
            dynamicSpeed = 1.0f + (error * 0.005f);
            dynamicSpeed = std::clamp(dynamicSpeed, 0.5f, 2.5f);
            state.targetSpeed = dynamicSpeed;
        }
    }
    // --- 2. Fallback Catch-up Logic ---
    else if (playerMoving && dist > 500.0f) { // User Request > 500
        shouldSprint = true;
        state.targetSpeed = 1.5f; 
    }

    // Stamina Check
    if (stamina <= 0.0f) {
        shouldSprint = false;
    }

    // --- State Machine (Edge Trigger) ---

    // Enter Sprint
    if (shouldSprint && !state.isCustomSprinting) {
        if (state.sprintCooldown <= 0.0f) {
            state.isCustomSprinting = true;
            state.sprintCooldown = 0.5f; // Debounce
        }
    }
    // Exit Sprint
    else if (!shouldSprint && state.isCustomSprinting) {
        state.isCustomSprinting = false;
        state.sprintCooldown = 1.0f; // Debounce
        state.targetSpeed = 1.0f; 
        
        // Force flag off immediately
        actor->actorState1.sprinting = 0;
    }

    // --- Continuous Enforcement ---
    if (state.isCustomSprinting) {
        // Bypass conflicts: Force sprinting flag every frame
        actor->actorState1.sprinting = 1;

        // Low-level Speed Compensation
        if (dist > 600.0f) {
             state.targetSpeed = std::max(state.targetSpeed, 2.0f);
        }
    }
}

void FollowerMovementManager::ApplyMovement(RE::Actor* actor, ActorState& state, float delta) {
    // Lerp Speed (0.5s smooth transition ~ 2.0f factor)
    float smoothing = 2.0f * delta; 
    state.currentSpeed = std::lerp(state.currentSpeed, state.targetSpeed, std::clamp(smoothing, 0.0f, 1.0f));
    
    // Apply Dynamic Speed Adjustment
    // We use GetBaseActorValue to get the clean speed, then multiply.
    float baseSpeed = actor->GetBaseActorValue(RE::ActorValue::kSpeedMult);
    if (baseSpeed <= 0.0f) baseSpeed = 100.0f; // Safety fallback

    float newSpeedMult = baseSpeed * state.currentSpeed;
    
    // Only apply if diff is significant to avoid spamming AV updates
    float currentAV = actor->GetActorValue(RE::ActorValue::kSpeedMult);
    if (std::abs(currentAV - newSpeedMult) > 1.0f) {
        actor->SetActorValue(RE::ActorValue::kSpeedMult, newSpeedMult);
    }
}

void FollowerMovementManager::UpdateFormationMovement(RE::Actor* actor, ActorState& state) {
    auto player = RE::PlayerCharacter::GetSingleton();
    if (!player) return;

    // Distance Check
    float dist = actor->GetPosition().GetDistance(player->GetPosition());
    
    // Dynamic Speed Scaling Logic
    if (dist > 1000.0f) {
        state.targetSpeed = 1.5f; // 150% speed
        // Force Sprinting state if possible (optional, SpeedMult 150 is usually fast enough)
    } else if (dist > 500.0f) {
        state.targetSpeed = 1.2f; // 120% speed
    } else if (dist < 200.0f) {
        state.targetSpeed = 1.0f; // Reset to normal
    } else {
        // Hysteresis buffer (200-500): Maintain 1.0 if we were slowing down, 
        // or just default to 1.0 to keep it simple.
        state.targetSpeed = 1.0f;
    }
    
    // Override: If player is sprinting, follower should match sprint speed
    if (player->IsSprinting()) {
        state.targetSpeed = std::max(state.targetSpeed, 1.5f);
    }
    
    if (dist > 2000.0f) return; 

    // Formation Logic
    int index = GetFollowerIndex(actor);
    float playerAngle = player->GetAngleZ();
    RE::NiPoint3 offset = GetFormationOffset(index, playerAngle);
    
    RE::NiPoint3 targetPos = player->GetPosition() + offset;
    
    // Apply Formation Target
    // Ideally we update the AI package target location.
    // For now, let's just use it for avoidance calculation or pathing hint if possible.
    // Since we don't have direct pathing control, we rely on standard follow package
    // BUT, standard follow package goes to Player.
    // To implement formation, we need to override the package target or use a "Guard" package on an invisible marker.
    // Or simpler: Push them towards the slot if they are close.
    
    // Impulse Logic for Formation
    // If close to player but not at slot, nudge them?
    // Hard to do without physics glitches.
    
    // Let's implement Dynamic Avoidance / Spacing here
    MultiFollowerManager::GetSingleton()->ForEachFollower([&](RE::Actor* other) {
        if (other != actor) {
            float spacing = 80.0f;
            if (actor->GetPosition().GetDistance(other->GetPosition()) < spacing) {
                // Push away
                RE::NiPoint3 dir = actor->GetPosition() - other->GetPosition();
                dir.Unitize();
                
                // Add "Virtual" velocity to state (not physics impulse to avoid flying)
                // We'll use this to influence movement if we could.
                // Since we can't easily, we might just set position? No.
                
                // Havok Impulse
                if (actor->Get3D()) {
                    // actor->Get3D()->world.ApplyImpulse(...)
                    // Safe way: modify speed/direction?
                }
            }
        }
    });
}

RE::NiPoint3 FollowerMovementManager::GetFormationOffset(int index, float playerAngle) {
    // Slot Logic
    // 0: Left Back 45 deg, Dist 150
    // 1: Right Back 45 deg, Dist 150
    // 2: Left Back 90 deg, Dist 200
    // 3: Right Back 90 deg, Dist 200
    
    float angleOffset = 0.0f;
    float distance = 150.0f;
    
    if (index % 2 == 0) {
        // Even: Left (Negative angle)
        angleOffset = -45.0f * (1 + (index / 2)); 
    } else {
        // Odd: Right (Positive angle)
        angleOffset = 45.0f * (1 + (index / 2));
    }
    
    // Convert degrees to radians
    float finalAngle = playerAngle + (angleOffset * 3.14159f / 180.0f);
    
    RE::NiPoint3 offset;
    offset.x = std::sin(finalAngle) * distance;
    offset.y = std::cos(finalAngle) * distance;
    offset.z = 0.0f;
    
    return offset;
}

int FollowerMovementManager::GetFollowerIndex(RE::Actor* actor) {
    int index = 0;
    int foundIndex = -1;
    MultiFollowerManager::GetSingleton()->ForEachFollower([&](RE::Actor* f) {
        if (f == actor) {
            foundIndex = index;
        }
        index++;
    });
    return foundIndex;
}

void FollowerMovementManager::UpdateAvoidance(RE::Actor* actor, ActorState& state) {
    auto player = RE::PlayerCharacter::GetSingleton();
    if (!player) return;

    // Only when moving and close
    // CommonLibSSE: actor->IsMoving()? Not direct. Check actorState.
    // if (!actor->IsMoving()) return; // Pseudo-code
    
    float dist = actor->GetPosition().GetDistance(player->GetPosition());
    if (dist > 200.0f) return;

    RE::NiPoint3 forward;
    
    // Try to get movement direction
    if (actor->GetActorRuntimeData().currentProcess && actor->GetActorRuntimeData().currentProcess->high) {
        forward = actor->GetActorRuntimeData().currentProcess->high->pathingCurrentMovementSpeed;
    }
    
    // If not moving, use facing
    if (forward.SqrLength() < 0.01f) {
        float angle = actor->GetAngleZ();
        forward.x = std::sin(angle);
        forward.y = std::cos(angle);
        forward.z = 0.0f;
    } else {
        forward.Unitize();
    }
    
    RE::NiPoint3 left = { -forward.y, forward.x, 0.0f };
    RE::NiPoint3 right = { forward.y, -forward.x, 0.0f };

    RE::NiPoint3 origin = actor->GetPosition();
    origin.z += 100.0f;

    float rayDist = 150.0f;
    RE::NiPoint3 hitPos;

    bool hitCenter = Raycast(actor, origin, origin + forward * rayDist, hitPos);
    bool hitLeft = Raycast(actor, origin, origin + (forward + left) * rayDist, hitPos);
    bool hitRight = Raycast(actor, origin, origin + (forward + right) * rayDist, hitPos);

    if (hitCenter || hitLeft || hitRight) {
        // Calculate Escape Vector
        // If center hit, move right (default) or away from player
        // Check if hit object is Player? Raycast usually hits static geometry unless configured.
        // To check for player, we need to know what we hit. Havok raycast returns body.
        
        // "Lu Yuan" Logic
        if (hitCenter && !player->IsMoving()) {
             // Side step
             // Play Animation? actor->NotifyAnimationGraph("SideStep");
        }
    }
}

void FollowerMovementManager::UpdateCombatSteering(RE::Actor* actor, ActorState& state, float delta) {
    auto target = actor->GetActorRuntimeData().currentCombatTarget.get().get();
    auto player = RE::PlayerCharacter::GetSingleton();
    
    if (!target || !player) {
        return;
    }

    // 2. 更新并获取战斗流派
    GetDynamicCombatStyle(actor, state, delta);

    // Get Hysteresis State (Create if not exists)
    // Note: Since this is called from Update which holds _lock if we were using ActorState inside _states,
    // but here we are using a separate map m_combatStates. 
    // We need to be careful about locking.
    // However, UpdateCombatSteering is called from ProcessLogic which is called from Update.
    // Update holds NO lock when calling ProcessLogic? 
    // Wait, Update calls:
    /*
        ActorState* state = nullptr;
        {
            std::lock_guard<std::mutex> lock(_lock);
            // find state
        }
        // ...
        ProcessLogic(...)
    */
    // So ProcessLogic runs without _lock held on _states map, but it passes `state` reference.
    // For `m_combatStates`, we need a lock if multiple threads access it.
    // Assuming single-threaded update per frame (Character::Update is sequential per actor), 
    // but multiple actors might update in parallel if engine does so?
    // Skyrim is mostly single threaded for gameplay logic.
    // Safe to access if we protect it or assume main thread.
    // Let's use the same _lock for safety.
    
    FollowerCombatState* combatState = nullptr;
    {
        std::lock_guard<std::mutex> lock(_lock);
        combatState = &m_combatStates[actor->GetFormID()];
    }

    // 3. Melee 动态步法 (Gap Closer & Stance)
    if (state.currentCombatStyle == CombatStyle::kMelee) {
        float distToTarget = actor->GetPosition().GetDistance(target->GetPosition());
        
        // Hysteresis Logic
        if (distToTarget > 250.0f && distToTarget < 800.0f) {
            combatState->isApproaching = true;
        } else if (distToTarget <= 150.0f) {
            combatState->isApproaching = false;
        }

        // Apply
        if (combatState->isApproaching) {
             // 突进：计算指向目标的向量
            RE::NiPoint3 moveDir = target->GetPosition() - actor->GetPosition();
            moveDir.z = 0.0f; // 忽略高度差
            
            // 注入：1.2倍速度全速突进
            ApplyVelocityOverride(actor, moveDir, 1.2f, false);
            return; // 覆盖原版移动
        }
        
        // 稳盘逻辑 (Combat Stance)
        if (distToTarget < 150.0f) {
            state.targetSpeed = 0.8f;
        } else {
            state.targetSpeed = 1.0f;
        }
    }
    // 4. Ranged & Magic 战术风筝 (Kiting)
    else if (state.currentCombatStyle == CombatStyle::kRanged || state.currentCombatStyle == CombatStyle::kMagic) {
        float distToTarget = actor->GetPosition().GetDistance(target->GetPosition());
        
        // Hysteresis Logic
        if (distToTarget < 350.0f) {
            combatState->isKiting = true;
        } else if (distToTarget > 600.0f) {
            combatState->isKiting = false;
        }

        // Apply
        if (combatState->isKiting) {
             // 危险区域：计算背离目标的向量 (Kiting)
            RE::NiPoint3 retreatDir = actor->GetPosition() - target->GetPosition();
            retreatDir.z = 0.0f;
            
            // 注入：1.0倍速度后撤 (IsKiting = true for WalkBackward anim)
            ApplyVelocityOverride(actor, retreatDir, 1.0f, true);
            return;
        } else {
            state.targetSpeed = 1.0f;
        }
    }

    // Cleanup states if switching styles (Optional, but good practice)
    if (state.currentCombatStyle != CombatStyle::kMelee) combatState->isApproaching = false;
    if (state.currentCombatStyle == CombatStyle::kMelee) combatState->isKiting = false;
}

bool FollowerMovementManager::IsTargetedByOtherFollower(RE::Actor* enemy, RE::Actor* me) {
    bool targeted = false;
    MultiFollowerManager::GetSingleton()->ForEachFollower([&](RE::Actor* f) {
        if (f != me) {
            auto fTarget = f->GetActorRuntimeData().currentCombatTarget.get().get();
            if (fTarget == enemy) {
                targeted = true;
            }
        }
    });
    return targeted;
}

RE::NiPoint3 FollowerMovementManager::GetCircleSlot(RE::Actor* target, int index, int totalAttackers) {
    if (!target) return RE::NiPoint3();
    
    float angleStep = 360.0f / (float)totalAttackers;
    float currentAngle = target->GetAngleZ() + (angleStep * index * 3.14159f / 180.0f);
    
    float dist = 150.0f; // Melee range approx
    
    RE::NiPoint3 offset;
    offset.x = std::sin(currentAngle) * dist;
    offset.y = std::cos(currentAngle) * dist;
    offset.z = 0.0f;
    
    return target->GetPosition() + offset;
}

RE::NiPoint3 FollowerMovementManager::GetPlayerVelocity() {
    auto player = RE::PlayerCharacter::GetSingleton();
    // This is often stored in high process or char controller
    // Simple way: check current and last frame pos (needs caching)
    // Or use internal velocity if available.
    // For now, return zero or placeholder.
    return RE::NiPoint3(0,0,0);
}

void FollowerMovementManager::UpdateCollision(RE::Actor* actor, ActorState& state) {
    auto player = RE::PlayerCharacter::GetSingleton();
    if (!player) return;

    // Check distance and facing
    float dist = actor->GetPosition().GetDistance(player->GetPosition());
    bool shouldDisable = false;

    if (dist < 100.0f) {
        // Check if player is moving towards follower
        // Simplified: just check close distance
        shouldDisable = true;
    }

    if (shouldDisable != state.collisionDisabled) {
        SetCollision(actor, !shouldDisable);
        state.collisionDisabled = shouldDisable;
    }
}

void FollowerMovementManager::SetCollision(RE::Actor* actor, bool enable) {
    if (!actor) return;
    
    // Use Actor::SetCollision to toggle (tcl-like but localized)
    // Actually CommonLibSSE exposes SetCollision on TESObjectREFR
    actor->SetCollision(enable);
    
    // Note: Disabling collision might make them fall if they don't have gravity handling.
    // But for short duration "Push Through" (100 units distance), it is usually fine or we should re-enable quickly.
    // If they start falling, update logic will re-enable because dist > 100.
}

void FollowerMovementManager::UpdateStuckCheck(RE::Actor* actor, ActorState& state, float delta) {
    if (!actor->IsMoving()) {
        state.stuckTimer = 0.0f;
        return;
    }

    float moveDist = actor->GetPosition().GetDistance(state.lastPosition);
    state.lastPosition = actor->GetPosition();

    // If moving but position barely changed
    if (moveDist < 5.0f * delta) { 
        state.stuckTimer += delta;
    } else {
        state.stuckTimer = 0.0f;
    }

    if (state.stuckTimer > 2.0f) {
        // Stuck!
        // Check if stuck with another follower?
        MultiFollowerManager::GetSingleton()->ForEachFollower([&](RE::Actor* other) {
            if (other != actor) {
                if (actor->GetPosition().GetDistance(other->GetPosition()) < 100.0f) {
                    // Overlapping with another follower
                    // Teleport slightly behind
                    
                    // Calculate "Behind" other follower
                    float angle = other->GetAngleZ();
                    RE::NiPoint3 offset;
                    offset.x = std::sin(angle) * 50.0f; // Behind is usually -y? depends on coord system
                    offset.y = std::cos(angle) * 50.0f; 
                    // Let's try -50 behind
                    
                    RE::NiPoint3 newPos = other->GetPosition();
                    // Just move slightly away
                    RE::NiPoint3 dir = actor->GetPosition() - other->GetPosition();
                    if (dir.SqrLength() < 0.01f) dir = {1, 0, 0}; // Random if exact overlap
                    dir.Unitize();
                    
                    newPos += dir * 100.0f;
                    
                    actor->SetPosition(newPos, true);
                    state.stuckTimer = 0.0f;
                    return; // Handled
                }
            }
        });
        
        // If not follower stuck, maybe stuck on geometry?
        // Standard pathing handles that usually.
        state.stuckTimer = 0.0f; // Reset anyway
    }
}

bool FollowerMovementManager::Raycast(RE::Actor* source, const RE::NiPoint3& start, const RE::NiPoint3& end, RE::NiPoint3& hitPos) {
    auto cell = source->GetParentCell();
    if (!cell) return false;
    auto world = cell->GetbhkWorld();
    if (!world) return false;

    // Havok Scale
    const float scale = 0.0142875f; // RE::bhkWorld::GetWorldScale();
    
    RE::hkpWorldRayCastInput input;
    input.from = RE::hkVector4(start.x * scale, start.y * scale, start.z * scale, 0);
    input.to = RE::hkVector4(end.x * scale, end.y * scale, end.z * scale, 0);
    
    RE::hkpWorldRayCastOutput output;
    
    // Cast
    // world->CastRay(input, output); // Accessing CastRay might need manual offset or address if not exposed in CLib
    
    // If output.hasHit ...
    return false;
}

FollowerMovementManager::CombatStyle FollowerMovementManager::GetDynamicCombatStyle(RE::Actor* actor, ActorState& state, float delta) {
    // 1. Check timer
    if (state.combatStyleCheckTimer > 0.0f) {
        state.combatStyleCheckTimer -= delta;
        return state.currentCombatStyle;
    }
    
    // 2. Reset timer (1 second)
    state.combatStyleCheckTimer = 1.0f;
    
    // 3. Check Equipment
    auto checkHand = [&](bool isLeft) -> int {
        // Returns: 0=Melee, 1=Ranged, 2=Magic
        auto equippedObj = actor->GetEquippedObject(isLeft);
        if (!equippedObj) return 0;
        
        if (equippedObj->IsWeapon()) {
            auto weap = equippedObj->As<RE::TESObjectWEAP>();
            if (weap) {
                if (weap->IsBow() || weap->IsCrossbow() || weap->IsStaff()) {
                    return 1; // Ranged
                }
            }
        } else if (equippedObj->Is(RE::FormType::Spell)) {
            auto spell = equippedObj->As<RE::SpellItem>();
            if (spell) {
                // Check if hostile/destruction
                // Associated Skill: Destruction = 20 (kDestruction)
                // We can also check spell type or archetype.
                // Simple check: Is Hostile and not Self
                bool isHostile = spell->GetDelivery() != RE::MagicSystem::Delivery::kSelf && 
                                 (spell->GetAssociatedSkill() == RE::ActorValue::kDestruction || 
                                  spell->IsHostile()); 
                
                if (spell->GetAssociatedSkill() == RE::ActorValue::kDestruction) return 2; // Magic
                if (isHostile) return 2;
            }
        }
        return 0;
    };
    
    int rightType = checkHand(false); // Right hand
    int leftType = checkHand(true);   // Left hand
    
    // Priority: Magic > Ranged > Melee? 
    // User: "Any hand has Bow/Crossbow/Staff -> Ranged"
    if (rightType == 1 || leftType == 1) {
        state.currentCombatStyle = CombatStyle::kRanged;
        return CombatStyle::kRanged;
    }
    
    // User: "Any hand has Spell (Destruction/Damage) -> Magic"
    if (rightType == 2 || leftType == 2) {
        state.currentCombatStyle = CombatStyle::kMagic;
        return CombatStyle::kMagic;
    }
    
    state.currentCombatStyle = CombatStyle::kMelee;
    return CombatStyle::kMelee;
}

void FollowerMovementManager::ApplyVelocityOverride(RE::Actor* a_actor, const RE::NiPoint3& a_worldDir, float a_speedScale, bool a_isKiting)
{
    if (!a_actor || !a_actor->Get3D()) return;

    // 1. 准备向量
    RE::NiPoint3 worldDir = a_worldDir;
    worldDir.Unitize(); // 归一化

    // 2. 世界坐标 -> 本地坐标转换
    // 获取角色的旋转矩阵并求逆（转置即为逆矩阵）
    RE::NiMatrix3 invActorRot = a_actor->Get3D()->world.rotate.Transpose();
    RE::NiPoint3 localDir = invActorRot * worldDir; // 变换到角色本地空间

    // 3. 计算极坐标 (角度和模长)
    float angleRad = atan2(localDir.x, localDir.y); // 计算弧度
    float angleDeg = angleRad * (180.0f / 3.14159265358979323846f); // 转角度

    // 4. 设置动画图变量 (欺骗动画系统)
    // "Speed" 通常 0-80 是走，80-370 是跑，>450 是冲刺
    float animSpeed = a_speedScale * 370.0f; 
    
    // Step 2: Fix Animation Graph confusion
    if (a_isKiting) {
        animSpeed = 150.0f; // Force Walk Speed to trigger WalkBackward
    }

    a_actor->SetGraphVariableFloat("Speed", animSpeed);
    a_actor->SetGraphVariableFloat("Direction", angleDeg); 
    
    // 兼容现代动作模组 (TDM/MCO/True Directional Movement)
    a_actor->SetGraphVariableFloat("movementDirection", angleDeg);
    a_actor->SetGraphVariableFloat("InputDirection", angleDeg);
    a_actor->SetGraphVariableFloat("InputMagnitude", a_speedScale);

    // 5. 物理引擎注入 (覆盖惯性)
    // 300.0f 是天际的标准跑步速度单位
    float physicsSpeed = 300.0f * a_speedScale;
    
    // Step 2: Fix Physics Speed for Kiting
    if (a_isKiting) {
        physicsSpeed = 160.0f * a_speedScale;
    }

    RE::NiPoint3 velocity = worldDir * physicsSpeed;
    
    SafeApplyHavokVelocity(a_actor, velocity);
}

void FollowerMovementManager::SafeApplyHavokVelocity(RE::Actor* a_actor, const RE::NiPoint3& a_velocity)
{
    // 获取 Havok 角色控制器
    // 注意：CommonLibSSE 中通常可以通过 charController 访问
    if (auto charController = a_actor->GetCharController()) {
        // 转换为 Havok 向量 (需要16字节对齐，CommonLib 封装类通常处理好了)
        RE::hkVector4 hkVel(a_velocity.x, a_velocity.y, a_velocity.z, 0.0f);
        charController->SetLinearVelocityImpl(hkVel);
    }
}
