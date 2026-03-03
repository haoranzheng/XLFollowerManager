#pragma once
#include <RE/Skyrim.h>
#include <vector>
#include <mutex>
#include <functional>
#include <algorithm>

class MultiFollowerManager {
public:
    static MultiFollowerManager* GetSingleton();

    bool AddFollower(RE::Actor* actor);
    bool RemoveFollower(RE::Actor* actor);
    bool IsFollower(RE::Actor* actor);

    // Iterate over valid followers
    void ForEachFollower(std::function<void(RE::Actor*)> callback);

    // Remove invalid handles
    void PruneInvalid();

private:
    MultiFollowerManager() = default;
    ~MultiFollowerManager() = default;
    MultiFollowerManager(const MultiFollowerManager&) = delete;
    MultiFollowerManager& operator=(const MultiFollowerManager&) = delete;

    std::vector<RE::ObjectRefHandle> _followers;
    mutable std::mutex _lock;
};
