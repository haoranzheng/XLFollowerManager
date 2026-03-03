#pragma once
#include <RE/Skyrim.h>
#include <REL/Relocation.h>

namespace Hooks
{
    void Install();

    class CharacterHook
    {
    public:
        static void Install();

    private:
        static void Update(RE::Character* a_actor, float a_delta);
        static inline REL::Relocation<decltype(Update)> _Update;
    };
}
