#include "Hooks.h"
#include "FollowerMovementManager.h"
#include "Logger.h"

namespace Hooks
{
    void Install()
    {
        CharacterHook::Install();
    }

    void CharacterHook::Install()
    {
        // Hook Character::Update (VTable Index 0xAD)
        // This is the standard update loop for actors (Characters)
        REL::Relocation<std::uintptr_t> vtable{ RE::Character::VTABLE[0] };
        _Update = vtable.write_vfunc(0x0AD, &CharacterHook::Update);
        
        SKSE::log::info("Character::Update Hook installed.");
    }

    void CharacterHook::Update(RE::Character* a_actor, float a_delta)
    {
        // 1. Basic Safety Checks (Strict)
        // If the actor is invalid, disabled, or 3D not loaded, we skip everything.
        // This prevents crashes and unnecessary processing.
        if (!a_actor || !a_actor->Is3DLoaded() || a_actor->IsDisabled()) {
            return;
        }

        // 2. Execute original logic FIRST
        // This ensures vanilla AI, physics integration, and other mods (like combat-ai-ng) 
        // perform their calculations and apply their Havok impulses first.
        _Update(a_actor, a_delta);

        // 3. Post-Update Override (The "Tug of War" Winner)
        // Check if this is a managed follower. If so, we execute our logic AFTER the original update.
        // This allows our ApplyVelocityOverride to overwrite any velocity set by previous systems,
        // giving us the "Final Say" on the actor's movement.
        if (FollowerMovementManager::GetSingleton()->IsManaged(a_actor)) {
            FollowerMovementManager::GetSingleton()->Update(a_actor, a_delta);
        }
    }
}
