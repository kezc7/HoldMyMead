#include "BrawlGuard.h"

namespace HoldMyMead::BrawlGuard
{
    namespace
    {
        constexpr RE::FormID kDGIntimidateFactionID = 0x0004CFA6;
        constexpr RE::FormID kCompanionsSingleCombatFactionID = 0x000880EC;
        constexpr RE::FormID kMQBladesSparringFactionID = 0x001092DD;
        constexpr RE::FormID kMQSovngardeSparringFactionID = 0x000F0A12;

        constexpr RE::FormID kDGIntimidateQuestID = 0x00047AE6;
        constexpr RE::FormID kCompanionsSingleCombatQuestID = 0x000880EB;
        constexpr RE::FormID kMQSkyHavenSparringQuestID = 0x001092D3;

        RE::TESFaction* g_dgFaction = nullptr;
        RE::TESFaction* g_companionsFaction = nullptr;
        RE::TESFaction* g_bladesFaction = nullptr;
        RE::TESFaction* g_sovngardeFaction = nullptr;

        RE::TESQuest* g_dgQuest = nullptr;
        RE::TESQuest* g_companionsQuest = nullptr;
        RE::TESQuest* g_bladesQuest = nullptr;

        std::atomic_bool g_brawlActive{ false };
        std::atomic<RE::FormID> g_dgOpponentID{ 0 };
        std::atomic<RE::FormID> g_lastOpponentID{ 0 };

        std::mutex g_logMutex;
        std::unordered_map<RE::FormID, std::chrono::steady_clock::time_point> g_lastLogTimes;

        class ScopedBoolGuard
        {
        public:
            explicit ScopedBoolGuard(bool& a_flag) noexcept : _flag(a_flag) { _flag = true; }
            ~ScopedBoolGuard() { _flag = false; }

            ScopedBoolGuard(const ScopedBoolGuard&) = delete;
            ScopedBoolGuard& operator=(const ScopedBoolGuard&) = delete;

        private:
            bool& _flag;
        };

        [[nodiscard]] bool IsBrawlActive() noexcept
        {
            return g_brawlActive.load(std::memory_order_relaxed);
        }

        [[nodiscard]] bool IsBrawlQuestID(RE::FormID a_formID) noexcept
        {
            return a_formID != 0 &&
                   ((g_dgQuest && g_dgQuest->GetFormID() == a_formID) ||
                    (g_companionsQuest && g_companionsQuest->GetFormID() == a_formID) ||
                    (g_bladesQuest && g_bladesQuest->GetFormID() == a_formID));
        }

        [[nodiscard]] bool IsInAnyBrawlFaction(const RE::Actor* a_actor)
        {
            if (!a_actor) {
                return false;
            }
            const std::array<const RE::TESFaction*, 4> factions{
                g_dgFaction,
                g_companionsFaction,
                g_bladesFaction,
                g_sovngardeFaction,
            };
            for (const auto* faction : factions) {
                if (faction && a_actor->IsInFaction(faction)) {
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] bool IsBrawlOpponent(const RE::Actor* a_actor, RE::FormID a_extraOpponentID = 0)
        {
            if (!a_actor || a_actor->IsPlayerRef()) {
                return false;
            }
            const auto id = a_actor->GetFormID();
            if (id != 0) {
                if (id == g_dgOpponentID.load(std::memory_order_relaxed)) {
                    return true;
                }
                if (a_extraOpponentID != 0 && id == a_extraOpponentID) {
                    return true;
                }
            }
            return IsInAnyBrawlFaction(a_actor);
        }

        [[nodiscard]] bool HasNonBrawlCombatTarget(const RE::Actor* a_actor, RE::FormID a_extraOpponentID = 0)
        {
            if (!a_actor) {
                return false;
            }
            if (auto* group = a_actor->GetCombatGroup()) {
                RE::BSReadLockGuard lock(group->lock);
                for (const auto& entry : group->targets) {
                    auto target = entry.targetHandle.get();
                    if (!target || target->IsPlayerRef() || target->IsDead()) {
                        continue;
                    }
                    if (!IsBrawlOpponent(target.get(), a_extraOpponentID)) {
                        return true;
                    }
                }
            }
            return false;
        }

        bool ShouldLogCalmed(RE::FormID a_actorID)
        {
            const auto now = std::chrono::steady_clock::now();
            std::scoped_lock lock(g_logMutex);
            auto [it, inserted] = g_lastLogTimes.emplace(a_actorID, now);
            if (inserted) {
                return true;
            }
            if (now - it->second >= 2s) {
                it->second = now;
                return true;
            }
            return false;
        }

        bool CalmInterloperNow(RE::Actor* a_actor, RE::FormID a_extraOpponentID = 0)
        {
            thread_local bool inCalmGuard = false;
            if (inCalmGuard) {
                return false;
            }
            ScopedBoolGuard guard(inCalmGuard);

            if (!a_actor || a_actor->IsPlayerRef() || a_actor->IsDead()) {
                return false;
            }
            if (IsBrawlOpponent(a_actor, a_extraOpponentID)) {
                return false;
            }
            if (HasNonBrawlCombatTarget(a_actor, a_extraOpponentID)) {
                return false;
            }

            a_actor->StopCombat();
            a_actor->StopAlarmOnActor();
            if (auto* state = a_actor->AsActorState(); state && state->IsWeaponDrawn()) {
                a_actor->DrawWeaponMagicHands(false);
            }
            a_actor->EvaluatePackage(true, false);

            const auto id = a_actor->GetFormID();
            if (ShouldLogCalmed(id)) {
                const char* rawName = a_actor->GetName();
                const std::string_view name = (rawName && rawName[0] != '\0') ? rawName : "<unnamed>";
                logger::info("Calmed interloper {} ({:08X}) during brawl", name, id);
            }
            return true;
        }

        void ScheduleCalm(RE::ActorHandle a_handle)
        {
            if (!a_handle) {
                return;
            }
            if (auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([a_handle]() {
                    auto actor = a_handle.get();
                    if (!actor) {
                        return;
                    }
                    if (!IsBrawlActive() || IsBrawlOpponent(actor.get())) {
                        return;
                    }
                    CalmInterloperNow(actor.get());
                });
            }
        }

        RE::FormID FindDGOpponentFromQuest()
        {
            if (!g_dgQuest) {
                return 0;
            }
            RE::BSReadLockGuard lock(g_dgQuest->aliasAccessLock);
            for (const auto* alias : g_dgQuest->aliases) {
                if (!alias) {
                    continue;
                }
                const char* aliasName = alias->aliasName.c_str();
                if (!aliasName || _stricmp(aliasName, "Opponent") != 0) {
                    continue;
                }
                if (auto it = g_dgQuest->refAliasMap.find(alias->aliasID); it != g_dgQuest->refAliasMap.end()) {
                    if (auto ref = it->second.get()) {
                        if (auto* actor = ref->As<RE::Actor>()) {
                            return actor->GetFormID();
                        }
                    }
                }
            }
            return 0;
        }

        void SweepLingeringAggro(RE::FormID a_lastOpponentID)
        {
            if (a_lastOpponentID == 0) {
                return;
            }
            auto* lists = RE::ProcessLists::GetSingleton();
            if (!lists) {
                return;
            }
            for (const auto& handle : lists->highActorHandles) {
                auto actor = handle.get();
                if (!actor || actor->IsPlayerRef() || actor->IsDead() || actor->GetFormID() == a_lastOpponentID) {
                    continue;
                }
                if (!actor->IsInCombat()) {
                    continue;
                }
                auto target = actor->GetActorRuntimeData().currentCombatTarget.get();
                if (target && target->GetFormID() == a_lastOpponentID) {
                    CalmInterloperNow(actor.get(), a_lastOpponentID);
                }
            }
        }

        struct CheckValidTargetHook
        {
            static bool thunk(RE::Actor* a_this, RE::TESObjectREFR& a_target)
            {
                if (IsBrawlActive() && a_this && !a_this->IsPlayerRef()) {
                    if (auto* targetActor = a_target.As<RE::Actor>()) {
                        if (!targetActor->IsPlayerRef() &&
                            (IsBrawlOpponent(a_this) || IsBrawlOpponent(targetActor))) {
                            return false;
                        }
                    }
                }
                return func(a_this, a_target);
            }

            static inline REL::Relocation<decltype(thunk)> func;
        };

        struct HandleHealthDamageHook
        {
            static void thunk(RE::Actor* a_this, RE::Actor* a_attacker, float a_damage)
            {
                if (IsBrawlActive() && a_this && a_attacker &&
                    !a_this->IsPlayerRef() && !a_attacker->IsPlayerRef()) {
                    const bool targetIsOpponent = IsBrawlOpponent(a_this);
                    const bool attackerIsOpponent = IsBrawlOpponent(a_attacker);
                    if (targetIsOpponent || attackerIsOpponent) {
                        if (!attackerIsOpponent) {
                            ScheduleCalm(a_attacker->GetHandle());
                        }
                        return;
                    }
                }
                func(a_this, a_attacker, a_damage);
            }

            static inline REL::Relocation<decltype(thunk)> func;
        };

        struct UpdateCombatHook
        {
            static void thunk(RE::Actor* a_this)
            {
                if (!IsBrawlActive()) {
                    func(a_this);
                    return;
                }

                thread_local bool inUpdateCombat = false;
                if (inUpdateCombat) {
                    func(a_this);
                    return;
                }
                ScopedBoolGuard guard(inUpdateCombat);

                if (a_this && !a_this->IsPlayerRef() && !IsBrawlOpponent(a_this)) {
                    auto target = a_this->GetActorRuntimeData().currentCombatTarget.get();
                    if (target && IsBrawlOpponent(target.get()) && CalmInterloperNow(a_this)) {
                        return;
                    }
                }
                func(a_this);
            }

            static inline REL::Relocation<decltype(thunk)> func;
        };

        class BrawlEventSink final :
            public RE::BSTEventSink<RE::TESCombatEvent>,
            public RE::BSTEventSink<RE::TESQuestStartStopEvent>,
            public RE::BSTEventSink<RE::TESQuestStageEvent>
        {
        public:
            static BrawlEventSink* GetSingleton()
            {
                static BrawlEventSink singleton;
                return &singleton;
            }

            static void Register()
            {
                auto* holder = RE::ScriptEventSourceHolder::GetSingleton();
                if (!holder) {
                    logger::warn("ScriptEventSourceHolder unavailable; event sinks not registered");
                    return;
                }
                holder->AddEventSink<RE::TESCombatEvent>(GetSingleton());
                holder->AddEventSink<RE::TESQuestStartStopEvent>(GetSingleton());
                holder->AddEventSink<RE::TESQuestStageEvent>(GetSingleton());
                logger::info("Registered combat and quest event sinks");
            }

            RE::BSEventNotifyControl ProcessEvent(
                const RE::TESCombatEvent* a_event,
                RE::BSTEventSource<RE::TESCombatEvent>*) override
            {
                if (!a_event) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                auto* actor = a_event->actor ? a_event->actor->As<RE::Actor>() : nullptr;
                auto* target = a_event->targetActor ? a_event->targetActor->As<RE::Actor>() : nullptr;

                const bool actorIsOpp = IsBrawlOpponent(actor);
                const bool targetIsOpp = IsBrawlOpponent(target);

                if (a_event->newState != RE::ACTOR_COMBAT_STATE::kNone) {
                    if (actorIsOpp || targetIsOpp) {
                        g_brawlActive.store(true, std::memory_order_relaxed);
                        if (actorIsOpp && actor && actor->GetFormID() != 0) {
                            g_lastOpponentID.store(actor->GetFormID(), std::memory_order_relaxed);
                        } else if (targetIsOpp && target && target->GetFormID() != 0) {
                            g_lastOpponentID.store(target->GetFormID(), std::memory_order_relaxed);
                        }

                        if (actor && target && !actor->IsPlayerRef() && !target->IsPlayerRef()) {
                            if (targetIsOpp && !actorIsOpp) {
                                ScheduleCalm(actor->GetHandle());
                            } else if (actorIsOpp && !targetIsOpp) {
                                ScheduleCalm(target->GetHandle());
                            }
                        }
                    }
                } else if (IsBrawlActive() && (actorIsOpp || targetIsOpp)) {
                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([]() { RefreshStateOnMainThread(); });
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }

            RE::BSEventNotifyControl ProcessEvent(
                const RE::TESQuestStartStopEvent* a_event,
                RE::BSTEventSource<RE::TESQuestStartStopEvent>*) override
            {
                if (!a_event) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                if (IsBrawlQuestID(a_event->formID)) {
                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([]() { RefreshStateOnMainThread(); });
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }

            RE::BSEventNotifyControl ProcessEvent(
                const RE::TESQuestStageEvent* a_event,
                RE::BSTEventSource<RE::TESQuestStageEvent>*) override
            {
                if (!a_event) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                if (IsBrawlQuestID(a_event->formID)) {
                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([]() { RefreshStateOnMainThread(); });
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void InstallHooks()
    {
        static std::once_flag once;
        std::call_once(once, []() {
            REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_Character[0] };

            const std::size_t idxCheckValidTarget = REL::Module::IsVR() ? 0x0D8 : 0x0D6;
            const std::size_t idxUpdateCombat = REL::Module::IsVR() ? 0x0E6 : 0x0E4;
            const std::size_t idxHandleHealthDamage = REL::Module::IsVR() ? 0x106 : 0x104;

            CheckValidTargetHook::func = vtbl.write_vfunc(idxCheckValidTarget, CheckValidTargetHook::thunk);
            UpdateCombatHook::func = vtbl.write_vfunc(idxUpdateCombat, UpdateCombatHook::thunk);
            HandleHealthDamageHook::func = vtbl.write_vfunc(idxHandleHealthDamage, HandleHealthDamageHook::thunk);

            logger::info(
                "Installed Character vtable hooks (CheckValidTarget=0x{:X}, UpdateCombat=0x{:X}, HandleHealthDamage=0x{:X})",
                idxCheckValidTarget,
                idxUpdateCombat,
                idxHandleHealthDamage);
        });
    }

    void InitData()
    {
        static std::once_flag once;
        std::call_once(once, []() {
            auto* dh = RE::TESDataHandler::GetSingleton();
            if (!dh) {
                logger::error("TESDataHandler unavailable at kDataLoaded");
                return;
            }

            g_dgFaction = dh->LookupForm<RE::TESFaction>(kDGIntimidateFactionID, "Skyrim.esm");
            g_companionsFaction = dh->LookupForm<RE::TESFaction>(kCompanionsSingleCombatFactionID, "Skyrim.esm");
            g_bladesFaction = dh->LookupForm<RE::TESFaction>(kMQBladesSparringFactionID, "Skyrim.esm");
            g_sovngardeFaction = dh->LookupForm<RE::TESFaction>(kMQSovngardeSparringFactionID, "Skyrim.esm");

            g_dgQuest = dh->LookupForm<RE::TESQuest>(kDGIntimidateQuestID, "Skyrim.esm");
            g_companionsQuest = dh->LookupForm<RE::TESQuest>(kCompanionsSingleCombatQuestID, "Skyrim.esm");
            g_bladesQuest = dh->LookupForm<RE::TESQuest>(kMQSkyHavenSparringQuestID, "Skyrim.esm");

            logger::info(
                "Resolved forms — Factions: DG={} Comp={} Blades={} Sov={}; Quests: DG={} Comp={} Blades={}",
                g_dgFaction != nullptr,
                g_companionsFaction != nullptr,
                g_bladesFaction != nullptr,
                g_sovngardeFaction != nullptr,
                g_dgQuest != nullptr,
                g_companionsQuest != nullptr,
                g_bladesQuest != nullptr);

            BrawlEventSink::Register();
        });
    }

    void ResetState()
    {
        g_brawlActive.store(false, std::memory_order_relaxed);
        g_dgOpponentID.store(0, std::memory_order_relaxed);
        g_lastOpponentID.store(0, std::memory_order_relaxed);

        std::scoped_lock lock(g_logMutex);
        g_lastLogTimes.clear();
    }

    void RefreshStateOnMainThread()
    {
        const bool wasActive = g_brawlActive.load(std::memory_order_relaxed);
        const auto prevLastOpponent = g_lastOpponentID.load(std::memory_order_relaxed);

        bool nowActive = false;
        RE::FormID dgOpp = 0;

        if (g_dgQuest && g_dgQuest->IsRunning()) {
            const auto stage = g_dgQuest->GetCurrentStageID();
            if (stage >= 10 && stage < 15) {
                nowActive = true;
                dgOpp = FindDGOpponentFromQuest();
                if (dgOpp != 0) {
                    g_lastOpponentID.store(dgOpp, std::memory_order_relaxed);
                }
            }
        }
        g_dgOpponentID.store(dgOpp, std::memory_order_relaxed);

        if (!nowActive) {
            if (auto* lists = RE::ProcessLists::GetSingleton()) {
                for (const auto& handle : lists->highActorHandles) {
                    auto actor = handle.get();
                    if (!actor || actor->IsPlayerRef() || !actor->IsInCombat()) {
                        continue;
                    }
                    if (IsInAnyBrawlFaction(actor.get())) {
                        nowActive = true;
                        if (actor->GetFormID() != 0) {
                            g_lastOpponentID.store(actor->GetFormID(), std::memory_order_relaxed);
                        }
                        break;
                    }
                }
            }
        }

        g_brawlActive.store(nowActive, std::memory_order_relaxed);

        if (!wasActive && nowActive) {
            logger::info("Brawl guard ENGAGED (DG opponent {:08X})", dgOpp);
        } else if (wasActive && !nowActive) {
            logger::info("Brawl guard RELEASED (last opponent {:08X})", prevLastOpponent);
            SweepLingeringAggro(prevLastOpponent);
            g_lastOpponentID.store(0, std::memory_order_relaxed);
        }
    }
}
