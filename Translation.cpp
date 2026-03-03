#include "Translation.h"
#include <filesystem>
#include <fstream>
#include <SKSE/SKSE.h>
#include <nlohmann/json.hpp>

using json = nlohmann::json;
namespace logger = SKSE::log;

Translation& Translation::Get() {
    static Translation instance;
    return instance;
}

void Translation::Load() {
    // 1. Try Plugin-specific directory
    std::filesystem::path paths[] = {
        "Data/SKSE/Plugins/XLFollowerManager/Translation",
        "Data/SKSE/Plugins/Translation" // Common shared folder
    };

    std::string language = "Chinese"; // TODO: Read from Skyrim.ini
    
    for (const auto& transPath : paths) {
        if (!std::filesystem::exists(transPath)) continue;

        auto file = transPath / (language + ".json");
        if (std::filesystem::exists(file)) {
            try {
                std::ifstream i(file);
                json j;
                i >> j;
                for (auto& [key, value] : j.items()) {
                    if (value.is_string()) {
                        _translations[key] = value.get<std::string>();
                    }
                }
                logger::info("Loaded translation from: {}", file.string());
                return; // Loaded successfully
            } catch (const std::exception& e) {
                logger::error("Failed to parse translation file {}: {}", file.string(), e.what());
            }
        }
    }
    logger::warn("Translation file not found for language: {}", language);
}

std::string Translation::Tr(const std::string& key) {
    auto it = _translations.find(key);
    if (it != _translations.end()) {
        return it->second;
    }
    return key;
}
