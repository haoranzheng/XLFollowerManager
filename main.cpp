#include <SKSE/SKSE.h>
#include "Logger.h" // Replace direct spdlog include with our wrapper

#include "FollowerManager.h"
#include "FollowerMovementManager.h" // Add this
#include "PCH.h"
#include "Config.h"
#include "FollowerManager.h"
#include "Translation.h"
#include "Hooks.h"
// #include <SKSEMenuFramework/UI.h> // 移除错误的引用
#include <SKSEMenuFramework.h> // 使用正确的头文件

// Setup Logger function is now in Logger.h, we can remove it here or call Logger::SetupLog()
// But since SKSEPluginLoad calls SetupLog(), we should update SKSEPluginLoad to use Logger::SetupLog()

// 定义一个简单的 LoadGameEvent Sink
class LoadGameHandler : public RE::BSTEventSink<RE::TESLoadGameEvent>
{
public:
    static LoadGameHandler* GetSingleton() {
        static LoadGameHandler singleton;
        return &singleton;
    }

    RE::BSEventNotifyControl ProcessEvent(const RE::TESLoadGameEvent* a_event, RE::BSTEventSource<RE::TESLoadGameEvent>* a_source) override {
        if (a_event) {
            // INFO("Game Loaded! Queueing Follower Discovery (Delayed)...");
            // if (FollowerMovementManager::GetSingleton()) {
            //    FollowerMovementManager::GetSingleton()->QueueDiscovery();
            // }
            INFO("[info] Game Loaded! Waiting for first frame...");
            if (FollowerMovementManager::GetSingleton()) {
                FollowerMovementManager::GetSingleton()->SetNeedsDiscovery(true);
            }
        }
        return RE::BSEventNotifyControl::kContinue;
    }
};

// Event Listener
void OnMessaging(SKSE::MessagingInterface::Message* msg) {
    if (msg->type == SKSE::MessagingInterface::kDataLoaded) {
        INFO("Skyrim Data Loaded! Initializing Prisma Follower Manager...");
        
        Config::GetSingleton()->Load();
        FollowerManager::GetSingleton()->Init();

        // 注册 Load Game 事件
        auto* eventSource = RE::ScriptEventSourceHolder::GetSingleton();
        if (eventSource) {
            eventSource->AddEventSink(LoadGameHandler::GetSingleton());
            INFO("Registered LoadGameEvent handler.");
        }

        // Register Debug Overlay
        SKSEMenuFramework::SetSection("XL Follower Debug");
        SKSEMenuFramework::AddSectionItem("Debug Overlay", []() {
            if (FollowerMovementManager::GetSingleton()) {
                FollowerMovementManager::GetSingleton()->DrawDebugOverlay();
            }
        });
    }
}

// Main Entry Point
SKSEPluginLoad(const SKSE::LoadInterface* skse) {
    SKSE::Init(skse);
    Logger::SetupLog();
    INFO("Logger Initialized Successfully");

    const auto* plugin = SKSE::PluginDeclaration::GetSingleton();
    INFO("{} {} is loading...", plugin->GetName(), plugin->GetVersion());

    // Load Translations
    Translation::Get().Load();

    // Register Messaging Interface
    SKSE::GetMessagingInterface()->RegisterListener(OnMessaging);

    // Install Hooks
    Hooks::Install();
    
    // Address Library check is implicit in CommonLibSSE-NG's SKSE::Init and hook install
    // But we can add a log if successful
    // If Address Library is missing, SKSE usually fails to load the plugin before we get here or crashes on hook install.
    // However, we can log that we passed the hook installation.
    INFO("Address Library loaded and hooks installed.");
    
    // Init SKSEMenuFramework (if linked)
    // Note: SKSEMenuFramework usually doesn't need explicit init if using the library, 
    // but we need to ensure we register the UI in OnMessaging or here.
    // We did it in OnMessaging.

    INFO("{} loaded successfully.", plugin->GetName());
    return true;
}
