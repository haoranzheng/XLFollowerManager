#pragma once
#include <string>
#include <unordered_map>

class Translation {
public:
    static Translation& Get();
    
    void Load();
    std::string Tr(const std::string& key);

private:
    Translation() = default;
    std::unordered_map<std::string, std::string> _translations;
};
