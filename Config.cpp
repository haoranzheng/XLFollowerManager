#include "Config.h"
#include <fstream>
#include "PCH.h" // For logger

Config* Config::GetSingleton() {
    static Config instance;
    return &instance;
}

bool Config::Load() {
    std::lock_guard<std::mutex> lock(_lock);
    
    // For now, just log that we loaded defaults
    logger::info("Config loaded (defaults used).");
    return true;
}
