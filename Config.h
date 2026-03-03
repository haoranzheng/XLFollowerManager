#pragma once

#include <string>
#include <mutex>

class Config {
public:
    static Config* GetSingleton();

    bool Load();
    
    // Example settings
    bool bEnableDebugLog = true;
    bool bEnableRecruit = false; // New setting: Recruit enabled?
    float fGuardRadius = 200.0f;
    float fGuardSpeed = 0.5f;

private:
    Config() = default;
    ~Config() = default;
    Config(const Config&) = delete;
    Config& operator=(const Config&) = delete;

    std::mutex _lock;
};
