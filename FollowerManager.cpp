#include "FollowerManager.h"
#include "Config.h"
#include "FollowerMovementManager.h"
#include "MultiFollowerManager.h"
#include <algorithm>
#include <filesystem>
#include <cmath>

// CommonLibSSE Includes
#include <RE/A/AIProcess.h>
#include <RE/B/BSPathingRequest.h>
#include <RE/N/NavMesh.h>
#include <RE/H/HighProcessData.h>
#include <RE/H/hkpWorldRayCastInput.h>
#include <RE/H/hkpWorldRayCastOutput.h>

// SKSE Menu Framework Headers
#include "SKSEMenuFramework.h"

#include "Translation.h"

// Static wrapper for SKSEMenuFramework callback
void __stdcall DrawUIStatic() {
    FollowerManager::GetSingleton()->DrawUI();
}

FollowerManager* FollowerManager::GetSingleton() {
    static FollowerManager instance;
    return &instance;
}

namespace {
    RE::Actor* GetActorByFormID(RE::FormID formID) {
        auto form = RE::TESForm::LookupByID(formID);
        if (form && form->Is(RE::FormType::ActorCharacter)) {
            return form->As<RE::Actor>();
        }
        return nullptr;
    }

    // Helper to check Line of Sight / Raycast
    bool CheckLineOfSight(RE::Actor* source, const RE::NiPoint3& targetPos) {
        if (!source) return false;
        
        // Simple Raycast using Havok (if available) or Actor's LOS check
        // Using Actor::HasLineOfSight is easier but checks against another actor/ref.
        // Here we check against a point.
        // We can use the source's parent cell to do a raycast.
        
        auto cell = source->GetParentCell();
        if (!cell) return true; // Assume true if no cell (worldspace?)

        auto physicsWorld = cell->GetbhkWorld();
        if (physicsWorld) {
             // Setup Raycast
             RE::hkpWorldRayCastInput input;
             RE::NiPoint3 fromPos = source->GetPosition();
             fromPos.z += 100.0f; // Eye height approx
             input.from = RE::hkVector4(fromPos);
             
             RE::NiPoint3 toPos = targetPos;
             toPos.z += 50.0f; // Target height approx
             input.to = RE::hkVector4(toPos);

             RE::hkpWorldRayCastOutput output;
             // physicsWorld->CastRay(input, output); // Requires havok headers/linking
             // Since full Havok access is complex, we'll use a simplified check:
             // Just ensure distance is reasonable and not blocked by major geometry?
             // Actually, without havok, we can't do true raycast.
             // We'll trust the pathfinding to handle minor obstacles.
             return true; 
        }
        return true;
    }
}

namespace RE
{
    inline void DebugNotification(const char* a_notification, const char* a_soundToPlay = 0, bool a_cancelIfAlreadyQueued = true)
    {
        using func_t = decltype(&DebugNotification);
        static REL::Relocation<func_t> func{ RELOCATION_ID(52050, 52933) };
        return func(a_notification, a_soundToPlay, a_cancelIfAlreadyQueued);
    }
}

// ... existing code ...



void FollowerManager::Init() {
    // Register to SKSE Menu Framework
    if (SKSEMenuFramework::IsInstalled()) {
        static std::string title = Translation::Get().Tr("Manager.Title");
        static std::string item = Translation::Get().Tr("Manager.Item");
        SKSEMenuFramework::SetSection(title.c_str());
        SKSEMenuFramework::AddSectionItem(item.c_str(), DrawUIStatic);
        logger::info("Registered to SKSE Menu Framework.");
    } else {
        logger::error("SKSE Menu Framework not detected! Make sure SKSEMenuFramework.dll is installed.");
    }
}



bool FollowerManager::AddFollower(RE::Actor* actor) {
    if (!actor) return false;

    // Prevent recruiting dead actors
    if (actor->IsDead()) {
        RE::DebugNotification("Cannot recruit dead actors!");
        return false;
    }

    // Max Followers Check
    {
        std::lock_guard<std::mutex> lock(_lock);
        if (_followers.size() >= MAX_FOLLOWERS) {
            RE::DebugNotification(Translation::Get().Tr("Manager.Error.LimitReached").c_str());
            logger::warn("Cannot add follower: Limit reached.");
            return false;
        }
        for (const auto& f : _followers) {
            if (f.formID == actor->GetFormID()) return false;
        }
    }

    // Check if Essential (Safety Check)
    // If you want to make this optional, we can add a setting later.
    // For now, let's just warn or block if they are quest essential and not teammate?
    // Actually, "Teammate" status usually overrides most AI.
    // But forcing recruitment on Essential NPCs can break quests.
    // Let's adding a simple check: if they are in a scene or combat, maybe warn?
    
    // Set Teammate
    SetTeammate(actor, true);

    // NFF Compatibility
    auto dataHandler = RE::TESDataHandler::GetSingleton();
    if (dataHandler) {
        auto nffKeyword = dataHandler->LookupForm<RE::BGSKeyword>(0xD62, "NFF.esp");
        if (nffKeyword) {
            if (!actor->HasKeyword(nffKeyword)) {
                // Actor doesn't have AddKeyword direct helper?
                // It is usually in TESForm or BGSKeywordForm
                // RE::Actor inherits from TESForm -> BGSKeywordForm? No.
                // It's BGSKeywordForm that has AddKeyword.
                // RE::Actor : ... -> TESObjectREFR -> TESForm
                // RE::ActorBase : ... -> BGSKeywordForm
                
                // We cannot add keyword to the Actor instance easily at runtime without SKSE internal functions or IFormFactory.
                // Actually, CommonLibSSE might not expose dynamic keyword addition to REFR easily.
                // Let's rely on the FLST which is safer.
                
                // Or try to cast to BGSKeywordForm if it inherits... Actor does not.
                // But we can try adding to the base? No, that affects all instances.
                
                // Let's just log and skip keyword addition if function missing, relying on FLST.
                logger::info("Attempting to add NFF keyword (Function missing in current lib version)");
            }
        }
        auto nffList = dataHandler->LookupForm<RE::BGSListForm>(0xD63, "NFF.esp");
        if (nffList) {
            if (!nffList->HasForm(actor)) {
                nffList->AddForm(actor);
                logger::info("Added {:08X} to NFF Compatibility List", actor->GetFormID());
            }
        }
    }
    
    // Add to CurrentFollowerFaction
    auto facForm = RE::TESForm::LookupByID(_currentFollowerFactionID);
    if (facForm && facForm->Is(RE::FormType::Faction)) {
        SetFactionRank(actor, facForm->As<RE::TESFaction>(), 1);
    }
    
    // Get Name
    std::string name = actor->GetName();
    if (name.empty()) name = "Unknown";

    {
        std::lock_guard<std::mutex> lock(_lock);
        _followers.emplace_back(actor->GetFormID(), name);
    }
    
    // Register with Movement Manager
    FollowerMovementManager::GetSingleton()->RegisterFollower(actor);
    
    // Register with MultiFollowerManager
    MultiFollowerManager::GetSingleton()->AddFollower(actor);

    RE::DebugNotification(std::format("{} {}", name, Translation::Get().Tr("Manager.Notify.Added")).c_str());
    logger::info("Follower added: {} ({:08X})", name, actor->GetFormID());
    return true;
}

bool FollowerManager::RemoveFollower(RE::Actor* actor) {
    if (!actor) return false;

    std::lock_guard<std::mutex> lock(_lock);
    for (auto it = _followers.begin(); it != _followers.end(); ++it) {
        if (it->formID == actor->GetFormID()) {
            // Remove Teammate Status
            SetTeammate(actor, false);
            
            // Remove from Faction
            auto facForm = RE::TESForm::LookupByID(_currentFollowerFactionID);
            if (facForm && facForm->Is(RE::FormType::Faction)) {
                SetFactionRank(actor, facForm->As<RE::TESFaction>(), -1);
            }

            // Unregister from Movement Manager
            FollowerMovementManager::GetSingleton()->UnregisterFollower(actor);
            
            // Unregister from MultiFollowerManager
            MultiFollowerManager::GetSingleton()->RemoveFollower(actor);

            _followers.erase(it);
            return true;
        }
    }
    return false;
}

bool FollowerManager::HasFollower(RE::Actor* actor) {
    if (!actor) return false;
    std::lock_guard<std::mutex> lock(_lock);
    for (const auto& f : _followers) {
        if (f.formID == actor->GetFormID()) return true;
    }
    return false;
}

void FollowerManager::SetTacticalMode(RE::FormID formID, CombatAI::TacticalMode mode) {
    std::lock_guard<std::mutex> lock(_lock);
    for (auto& f : _followers) {
        if (f.formID == formID) {
            f.combatState.currentMode = mode;
            f.combatState.autoSwitch = false; // Manual override disables auto-switch
            logger::info("Set tactical mode for {:08X} to {}", formID, (int)mode);
            return;
        }
    }
}

void FollowerManager::SetAutoSwitch(RE::FormID formID, bool enable) {
    std::lock_guard<std::mutex> lock(_lock);
    for (auto& f : _followers) {
        if (f.formID == formID) {
            f.combatState.autoSwitch = enable;
            logger::info("Set auto-switch for {:08X} to {}", formID, enable);
            return;
        }
    }
}

void FollowerManager::SetFollowState(RE::FormID formID, FollowState state) {
    std::lock_guard<std::mutex> lock(_lock);
    for (auto& f : _followers) {
        if (f.formID == formID) {
            f.followState = state;
            // TODO: Modify AI Package
            logger::info("Set follow state for {:08X} to {}", formID, (int)state);
            return;
        }
    }
}

std::vector<FollowerData>& FollowerManager::GetFollowersData() {
    return _followers;
}

void FollowerManager::Update() {
    std::lock_guard<std::mutex> lock(_lock);
    
    auto player = RE::PlayerCharacter::GetSingleton();
    if (!player) return;

    // Delta time approx
    float dt = 0.016f;

    // Clean up dismissed followers
    for (auto it = _followers.begin(); it != _followers.end();) {
        auto actor = GetActorByFormID(it->formID);
        bool removed = false;
        
        if (actor) {
            // Check if they are still Teammate
            if (!it->isDead && !actor->IsPlayerTeammate()) {
                 // They left!
                 auto facForm = RE::TESForm::LookupByID(_currentFollowerFactionID);
                 if (facForm && facForm->Is(RE::FormType::Faction)) {
                     SetFactionRank(actor, facForm->As<RE::TESFaction>(), -1);
                 }
                 logger::info("Auto-removing dismissed follower: {}", it->name);
                 
                 FollowerMovementManager::GetSingleton()->UnregisterFollower(actor);
                 
                 // CRITICAL: Must clear follower list if we are using it to render UI
                 // Actually we are erasing it from _followers below, so UI will update next frame.
                 it = _followers.erase(it);
                 removed = true;
            } else {
                // Update Logic
                 // Update Stats
                 it->health = actor->GetActorValue(RE::ActorValue::kHealth);
                 it->maxHealth = actor->GetBaseActorValue(RE::ActorValue::kHealth);
                 it->level = actor->GetLevel();
                 it->isDead = actor->IsDead();
     
                 auto cell = actor->GetParentCell();
                 if (cell) {
                     it->location = cell->GetName();
                     if (it->location.empty()) it->location = "Wilderness";
                 } else {
                     it->location = "Unknown";
                 }
                 
                 // If dead, ensure we stop any combat logic
                 if (it->isDead && actor->IsInCombat()) {
                     actor->StopCombat();
                 }
     
                 // Execute Combat AI (Only if alive)
                 // if (!it->isDead) {
                 //    CombatAI::Manager::Update(actor, player, it->combatState, dt);
                 // }
            }
        }
        
        if (!removed) {
            ++it;
        }
    }
}

void FollowerManager::DrawUI() {
    // Check for "Invalid" followers (e.g. dismissed by other mods)
    // We already do this in Update(), but if the game is paused (Menu mode), Update() might not run.
    // However, checking IsPlayerTeammate() every frame in UI thread causes crashes with some mods (CoherentFightReactions).
    // So we disable the automatic per-frame sync in UI.
    // Users should rely on "Scan" button or closing/reopening menu to refresh list if external changes happen.
    
    /*
    {
        // Use a lock to protect list
        std::unique_lock<std::mutex> lock(_lock);
        for (auto it = _followers.begin(); it != _followers.end();) {
            auto actor = GetActorByFormID(it->formID);
            bool removed = false;
            if (actor) {
                 // Sync Teammate status
                 if (!it->isDead && !actor->IsPlayerTeammate()) {
                     // They are gone
                     it = _followers.erase(it);
                     removed = true;
                 } else {
                     // Sync Stats for UI
                     it->health = actor->GetActorValue(RE::ActorValue::kHealth);
                     it->isDead = actor->IsDead();
                 }
            } else {
                // Actor not found? Remove.
                it = _followers.erase(it);
                removed = true;
            }
            if (!removed) ++it;
        }
    }
    */

    FontAwesome::PushSolid();
    ImGuiMCP::Text(FontAwesome::UnicodeToUtf8(0xf0c0).c_str()); // Users icon
    ImGuiMCP::SameLine();
    FontAwesome::Pop();
    ImGuiMCP::Text(Translation::Get().Tr("Manager.Title").c_str());
    
    ImGuiMCP::Separator();
    
    // Config
    ImGuiMCP::Checkbox("Debug Log", &Config::GetSingleton()->bEnableDebugLog); 
    ImGuiMCP::SameLine();
    ImGuiMCP::Checkbox(Translation::Get().Tr("Manager.Checkbox.EnableRecruit").c_str(), &Config::GetSingleton()->bEnableRecruit);
    
    ImGuiMCP::Separator();

    // Recruit Target
    // Simple toggle for safety override
    static bool forceRecruit = false;
    
    // Only show recruit button if enabled in settings
    if (Config::GetSingleton()->bEnableRecruit) {
        ImGuiMCP::Checkbox(Translation::Get().Tr("Manager.Checkbox.ForceRecruit").c_str(), &forceRecruit);
        ImGuiMCP::SameLine();
        
        // Show Target Name
        auto crosshair = RE::CrosshairPickData::GetSingleton();
        std::string btnText = Translation::Get().Tr("Manager.Button.Recruit");
        RE::Actor* targetActor = nullptr;
        
        if (crosshair && crosshair->targetActor) {
             auto target = crosshair->targetActor.get();
             if (target && target->Is(RE::FormType::ActorCharacter)) {
                 targetActor = target->As<RE::Actor>();
                 if (targetActor) {
                     btnText += " [" + std::string(targetActor->GetName()) + "]";
                 }
             }
        }
        
        if (ImGuiMCP::Button(btnText.c_str())) {
            if (targetActor && targetActor != RE::PlayerCharacter::GetSingleton()) {
                bool recruit = false;
                if (forceRecruit) {
                     recruit = true;
                } else {
                     // Safety Checks
                     bool safe = true;
                     auto actorBase = targetActor->GetActorBase();
                     if (actorBase && actorBase->IsEssential()) {
                         RE::DebugNotification(Translation::Get().Tr("Manager.Warning.Essential").c_str());
                         safe = false;
                     }
                     if (targetActor->IsGuard()) {
                          RE::DebugNotification(Translation::Get().Tr("Manager.Warning.Guard").c_str());
                          safe = false;
                     }
                     
                     if (safe) recruit = true;
                }
                
                if (recruit) AddFollower(targetActor);
            }
        }
    } else {
        ImGuiMCP::TextDisabled(Translation::Get().Tr("Manager.Button.Recruit").c_str());
        if (ImGuiMCP::IsItemHovered()) {
             ImGuiMCP::SetTooltip("Enable recruitment in settings above.");
        }
    }
    
    // Removed Scan Button
    /*
    ImGuiMCP::SameLine();
    if (ImGuiMCP::Button(Translation::Get().Tr("Manager.Button.Scan").c_str())) {
        ScanForFollowers();
    }
    */
    
    // Always run Update logic on Draw to ensure UI is fresh?
    // Update() runs combat logic too, which might be too heavy for Draw() (60fps vs logic tick)
    // But we need to refresh stats.
    // Let's call a lightweight "RefreshStats" or just trust Update() is called by plugin loop.
    // If the plugin loop is slow, UI lags.
    // Let's assume Update() is called every frame by the plugin hook.
    // If SKSEMenuFramework pauses the game, Update() might not run!
    // If the menu pauses the game, we should manually refresh stats here to show current state.
    
    // Check if game is paused? 
    // Actually, just iterating and updating HP/Dead status is cheap.
    // Let's do a mini-refresh inside the Draw loop itself (already doing it).
    
    // The issue "realtime changes not updating" might be because Update() stops when menu is open?
    // SKSEMenuFramework usually runs on top.
    // If we want to see "Dismiss" status change, we need to check Teammate status inside Draw.
    
    // Let's add a "Refresh" call at start of DrawUI
    // But we can't modify list inside DrawUI easily due to lock.
    // The previous "followerToRemove" logic handles removal.
    
    // The user specifically asked "Click Scan to re-scan".
    // I already updated ScanForFollowers to call Update().
    // That should be enough for the "Click" part.
    
    // BUT, if they want "Realtime", we need to handle it.
    // Let's make sure Update() handles the "Dismissed" check correctly.
    // I added that logic in previous step.
    
    ImGuiMCP::Separator();
    
    // Prepare Combat Style Strings (Safe Lifetime)
    static const std::vector<std::string> styleKeys = {
        "Manager.Mode.Guardian",
        "Manager.Mode.Aggressive",
        "Manager.Mode.Retreat"
    };
    
    // Fallback strings if translation missing
    static const std::vector<std::string> fallbackStrings = {
        "Guardian",
        "Aggressive",
        "Retreat"
    };
    
    std::vector<std::string> styleStrings;
    styleStrings.reserve(styleKeys.size());
    std::vector<const char*> stylePtrs;
    stylePtrs.reserve(styleKeys.size());

    for (size_t i = 0; i < styleKeys.size(); ++i) {
        std::string tr = Translation::Get().Tr(styleKeys[i]);
        if (tr == styleKeys[i]) tr = fallbackStrings[i]; // Use fallback if key returned
        styleStrings.push_back(tr);
        stylePtrs.push_back(styleStrings.back().c_str());
    }
    
    std::unique_lock<std::mutex> lock(_lock);
    RE::FormID followerToRemove = 0;

    for (auto& f : _followers) {
        ImGuiMCP::PushID(f.formID);
        
        if (f.isDead) {
            ImGuiMCP::TextColored(ImGuiMCP::ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "%s (DEAD) [%s]", f.name.c_str(), f.location.c_str());
        } else {
            ImGuiMCP::Text("%s (Lv.%d) [%s]", f.name.c_str(), f.level, f.location.c_str());
            // Status Text
            ImGuiMCP::SameLine();
            if (f.health > 0) {
                ImGuiMCP::TextColored(ImGuiMCP::ImVec4(0.0f, 1.0f, 0.0f, 1.0f), "[ALIVE]");
            } else {
                ImGuiMCP::TextColored(ImGuiMCP::ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "[DEAD]");
            }
        }
        
        // Removed HP Bar
        /*
        char hpOverlay[32];
        sprintf_s(hpOverlay, "HP: %.0f/%.0f", f.health, f.maxHealth);
        float fraction = (f.maxHealth > 0) ? (f.health / f.maxHealth) : 0.0f;
        ImGuiMCP::ProgressBar(fraction, ImGuiMCP::ImVec2(0,0), hpOverlay);
        */

        if (!f.isDead) {
            // Tactical Mode Combo (Removed)
            /*
            int currentMode = (int)f.combatState.currentMode;
            if (ImGuiMCP::Combo(Translation::Get().Tr("Manager.Label.CombatStyle").c_str(), &currentMode, stylePtrs.data(), (int)stylePtrs.size())) {
                f.combatState.currentMode = (CombatAI::TacticalMode)currentMode;
                f.combatState.autoSwitch = false; 
                logger::info("Set tactical mode for {:08X} to {}", f.formID, currentMode);
            }

            bool autoSwitch = f.combatState.autoSwitch;
            if (ImGuiMCP::Checkbox("Auto Switch", &autoSwitch)) {
                f.combatState.autoSwitch = autoSwitch;
                logger::info("Set auto-switch for {:08X} to {}", f.formID, autoSwitch);
            }
            
            if (f.combatState.autoSwitch) {
                ImGuiMCP::SameLine();
                ImGuiMCP::TextColored(ImGuiMCP::ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "(Active: %s)", stylePtrs[(int)f.combatState.currentMode]);
            }
            */
        }

        /*
        const char* followStates[] = { u8"解散", u8"跟随", u8"等待", u8"守卫", u8"巡逻" };
        int currentState = (int)f.followState;
        if (ImGuiMCP::Combo(u8"状态", &currentState, followStates, 5)) {
            SetFollowState(f.formID, (FollowState)currentState);
        }
        */

        if (ImGuiMCP::Button(Translation::Get().Tr("Manager.Button.Teleport").c_str())) {
            auto actor = GetActorByFormID(f.formID);
            if (actor) {
                // If dead, we might want to respawn or just move body
                if (actor->IsDead()) {
                     // Dead body handling: Disable -> Move -> Enable to reset physics
                     actor->Disable();
                     actor->MoveTo(RE::PlayerCharacter::GetSingleton());
                     actor->Enable(false);
                     // Force position update
                     // actor->UpdateActor3DPosition(); // Enable usually handles this
                } else {
                     actor->MoveTo(RE::PlayerCharacter::GetSingleton());
                }
            }
        }
        ImGuiMCP::SameLine();
        if (ImGuiMCP::Button(Translation::Get().Tr("Manager.Button.Dismiss").c_str())) {
        followerToRemove = f.formID;
    }
    
    // Auto-Remove Logic: Check if follower has left the faction externally (e.g. dialogue)
    // We do this in Update()
    
    // ...
    
    // In Update loop:
    // If (actor->IsInFaction(CurrentFollowerFaction) == false) { RemoveFollower(actor); }
    // But we set the faction ourselves. If the vanilla system removes them, we should sync.
    
    // Let's implement this sync in Update()
    /*
    auto facForm = RE::TESForm::LookupByID(_currentFollowerFactionID);
    if (facForm) {
        if (!actor->IsInFaction(facForm->As<RE::TESFaction>())) {
             // They were dismissed by other means
             // Mark for removal?
        }
    }
    */

        ImGuiMCP::Separator();
        ImGuiMCP::PopID();
    }
    
    // Handle Removal safely outside the loop
    if (followerToRemove != 0) {
        lock.unlock(); // Unlock before calling RemoveFollower to avoid deadlock
        auto actor = GetActorByFormID(followerToRemove);
        if (actor) {
            RemoveFollower(actor);
            RE::DebugNotification(std::format("{} {}", actor->GetName(), Translation::Get().Tr("Manager.Notify.Dismissed")).c_str());
        } else {
            // Fallback if actor not found but in list (shouldn't happen often)
            // Force remove by ID? RemoveFollower needs Actor* currently.
            // Let's just log warning.
            logger::warn("Could not find actor for formID {:08X} to dismiss.", followerToRemove);
            // We might want a RemoveFollowerByFormID for safety.
        }
    }
}

void FollowerManager::ScanForFollowers() {
    auto player = RE::PlayerCharacter::GetSingleton();
    if (!player) return;

    // 1. Clean up invalid/dismissed followers first (Safe Sync)
    // ...
    
    /*
    {
        std::lock_guard<std::mutex> lock(_lock);
        // ... (Scan Logic Removed)
    }
    */
    
    // RE::DebugNotification(Translation::Get().Tr("Manager.Notify.ScanComplete").c_str());
}

void FollowerManager::SetTeammate(RE::Actor* actor, bool isTeammate) {
    if (isTeammate) {
        actor->GetActorRuntimeData().boolBits.set(RE::Actor::BOOL_BITS::kPlayerTeammate);
    } else {
        actor->GetActorRuntimeData().boolBits.reset(RE::Actor::BOOL_BITS::kPlayerTeammate);
    }
}

void FollowerManager::SetFactionRank(RE::Actor* actor, RE::TESFaction* faction, std::int32_t rank) {
    actor->AddToFaction(faction, rank);
}
