#include "MultiFollowerManager.h"

MultiFollowerManager* MultiFollowerManager::GetSingleton() {
    static MultiFollowerManager instance;
    return &instance;
}

bool MultiFollowerManager::AddFollower(RE::Actor* actor) {
    if (!actor) return false;

    // Validate handle
    auto handle = actor->GetHandle();
    if (!handle) return false;

    std::lock_guard<std::mutex> lock(_lock);

    // Check duplicates
    for (const auto& h : _followers) {
        if (h.get().get() == actor) return false;
    }

    _followers.push_back(handle);
    return true;
}

bool MultiFollowerManager::RemoveFollower(RE::Actor* actor) {
    if (!actor) return false;

    std::lock_guard<std::mutex> lock(_lock);
    
    auto it = std::remove_if(_followers.begin(), _followers.end(), 
        [actor](const RE::ObjectRefHandle& h) {
            auto ptr = h.get();
            return ptr && ptr.get() == actor;
        });

    if (it != _followers.end()) {
        _followers.erase(it, _followers.end());
        return true;
    }
    return false;
}

bool MultiFollowerManager::IsFollower(RE::Actor* actor) {
    if (!actor) return false;

    std::lock_guard<std::mutex> lock(_lock);
    for (const auto& h : _followers) {
        auto ptr = h.get();
        if (ptr && ptr.get() == actor) return true;
    }
    return false;
}

void MultiFollowerManager::PruneInvalid() {
    std::lock_guard<std::mutex> lock(_lock);
    auto it = std::remove_if(_followers.begin(), _followers.end(), 
        [](const RE::ObjectRefHandle& h) {
            return !h || !h.get();
        });
    _followers.erase(it, _followers.end());
}

void MultiFollowerManager::ForEachFollower(std::function<void(RE::Actor*)> callback) {
    if (!callback) return;

    // Snapshot to avoid lock during callback
    std::vector<RE::ObjectRefHandle> snapshot;
    {
        std::lock_guard<std::mutex> lock(_lock);
        snapshot = _followers;
    }

    for (const auto& h : snapshot) {
        auto ptr = h.get();
        if (ptr) {
            auto actor = ptr->As<RE::Actor>();
            if (actor && !actor->IsDisabled()) {
                callback(actor);
            }
        }
    }
}
