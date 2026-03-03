#pragma once
#include <spdlog/sinks/basic_file_sink.h>
#include <SKSE/SKSE.h>
#include <RE/Skyrim.h>

namespace Logger {
    inline void SetupLog() {
        auto logsFolder = SKSE::log::log_directory();
        if (!logsFolder) {
            SKSE::stl::report_and_fail("SKSE log_directory not provided, logs disabled.");
            return;
        }
        auto pluginName = SKSE::PluginDeclaration::GetSingleton()->GetName();
        auto logFilePath = *logsFolder / std::format("{}.log", pluginName);
        auto fileLoggerPtr = std::make_shared<spdlog::sinks::basic_file_sink_mt>(logFilePath.string(), true);
        auto loggerPtr = std::make_shared<spdlog::logger>("log", std::move(fileLoggerPtr));
        
        // 设置格式：[%Y-%m-%d %H:%M:%S.%e] [%l] %v
        loggerPtr->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
        
        spdlog::set_default_logger(std::move(loggerPtr));
        spdlog::set_level(spdlog::level::info);
        spdlog::flush_on(spdlog::level::info);
    }

    // Formatter helper
    inline std::string FormatForm(RE::TESForm* form) {
        if (!form) return "NULL";
        return std::format("Name: [{}], FormID: [{:08X}]", form->GetName(), form->GetFormID());
    }
}

// Macros
#define INFO(...) spdlog::info(__VA_ARGS__)
#define WARN(...) spdlog::warn(__VA_ARGS__)
#define ERROR(...) spdlog::error(__VA_ARGS__)
#define DEBUG(...) spdlog::debug(__VA_ARGS__)

// Special macro for forms
#define INFO_FORM(msg, form) spdlog::info("{} {}", msg, Logger::FormatForm(form))
