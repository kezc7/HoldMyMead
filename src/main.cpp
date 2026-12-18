#include "BrawlGuard.h"

namespace
{
    std::filesystem::path ResolveSkseLogPath(std::string_view a_fileName)
    {
        PWSTR docs = nullptr;
        if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs)) && docs) {
            std::filesystem::path p(docs);
            ::CoTaskMemFree(docs);
            p /= L"My Games";
            std::error_code ec;
            if (REL::Module::IsVR()) {
                p /= L"Skyrim VR";
            } else if (::GetModuleHandleA("steam_api64.dll") == nullptr &&
                       std::filesystem::exists(p / L"Skyrim Special Edition GOG", ec)) {
                p /= L"Skyrim Special Edition GOG";
            } else {
                p /= L"Skyrim Special Edition";
            }
            p /= L"SKSE";
            std::filesystem::create_directories(p, ec);
            p /= a_fileName;
            return p;
        }
        if (docs) {
            ::CoTaskMemFree(docs);
        }
        if (auto dir = logger::log_directory()) {
            *dir /= a_fileName;
            return *dir;
        }
        SKSE::stl::report_and_fail("Failed to find standard SKSE logging directory"sv);
    }

    void InitializeLog()
    {
        const auto logPath = ResolveSkseLogPath("HoldMyMead.log"sv);
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(logPath.string(), true);
        auto log = std::make_shared<spdlog::logger>("HoldMyMead"s, std::move(sink));
        log->set_level(spdlog::level::info);
        log->flush_on(spdlog::level::info);
        spdlog::set_default_logger(std::move(log));
        spdlog::set_pattern("[%H:%M:%S.%e] [%l] %v"s);
    }

    void OnSKSEMessage(SKSE::MessagingInterface::Message* a_msg)
    {
        if (!a_msg) {
            return;
        }
        switch (a_msg->type) {
        case SKSE::MessagingInterface::kPostLoad:
            HoldMyMead::BrawlGuard::InstallHooks();
            break;
        case SKSE::MessagingInterface::kDataLoaded:
            HoldMyMead::BrawlGuard::InitData();
            break;
        case SKSE::MessagingInterface::kPreLoadGame:
        case SKSE::MessagingInterface::kNewGame:
            HoldMyMead::BrawlGuard::ResetState();
            break;
        case SKSE::MessagingInterface::kPostLoadGame:
            if (a_msg->data != nullptr) {
                HoldMyMead::BrawlGuard::RefreshStateOnMainThread();
            } else {
                HoldMyMead::BrawlGuard::ResetState();
            }
            break;
        default:
            break;
        }
    }
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
    if (!a_skse || a_skse->IsEditor()) {
        return false;
    }

    SKSE::Init(a_skse);
    InitializeLog();

    logger::info("HoldMyMead v1.0.0 loaded on Skyrim {}", REL::Module::get().version().string());

    auto* messaging = SKSE::GetMessagingInterface();
    if (!messaging || !messaging->RegisterListener("SKSE", OnSKSEMessage)) {
        logger::error("Failed to register SKSE messaging listener");
        return false;
    }

    return true;
}
