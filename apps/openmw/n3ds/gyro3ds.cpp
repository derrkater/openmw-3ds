#include "gyro3ds.hpp"

#include <platform3ds/log.hpp>

#include "../mwbase/environment.hpp"
#include "../mwbase/inputmanager.hpp"
#include "../mwbase/statemanager.hpp"
#include "../mwbase/windowmanager.hpp"
#include "../mwbase/world.hpp"
#include "../mwmechanics/creaturestats.hpp"
#include "../mwmechanics/drawstate.hpp"
#include "../mwmechanics/weapontype.hpp"
#include "../mwworld/class.hpp"
#include "../mwworld/containerstore.hpp"
#include "../mwworld/datetimemanager.hpp"
#include "../mwworld/esmstore.hpp"
#include "../mwworld/ptr.hpp"

#include <components/esm/defs.hpp>
#include <components/esm/refid.hpp>
#include <components/esm3/effectlist.hpp>
#include <components/esm3/loadench.hpp>
#include <components/esm3/loadspel.hpp>
#include <components/esm3/loadweap.hpp>
#include <components/settings/values.hpp>

#include <osg/Math>

#include <3ds.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace omw3ds
{
    namespace
    {
        // The gyroscope's part of HID shared memory (3dbrew, HID Shared Memory), in words: the index of the newest of
        // 32 samples, then the samples. About 100 a second, so a few per frame.
        constexpr unsigned kGyroIndex = 86 + 4;
        constexpr unsigned kGyroSamples = 86 + 8;
        constexpr unsigned kSampleCount = 32;

        constexpr double kTicksPerSecond = SYSCLOCK_ARM11;
        constexpr double kRetrySeconds = 1.0; // after a failed start
        constexpr double kSettleSeconds = 0.2; // a sensor just powered reads anything
        constexpr double kStaleSeconds = 0.25; // later, the 32 samples may have gone round (loading, sleep)

        // Degrees per second. Under kStill the view doesn't move at all, up to kSteady it moves less than the console:
        // no jump at the edge of the dead zone, and a trembling hand still aims.
        constexpr float kStill = 0.5f;
        constexpr float kSteady = 2.0f;
        // The resting offset: the average of a second in which no axis varied more than this, if small enough to be one.
        constexpr float kRestSpread = 1.5f;
        constexpr float kRestMax = 5.0f;
        constexpr float kRestSeconds = 1.0f;

        bool sRunning = false;
        float sCountsPerDps = 0.f; // 0 until asked
        u64 sStartTick = 0; // when started, or when that last failed
        u64 sReadTick = 0;
        u32 sLastSample = 0;
        std::array<float, 3> sRest = {}; // degrees per second, kept when the sensor stops

        struct RestWindow
        {
            float mSeconds = 0.f;
            std::array<float, 3> mMin = {}, mMax = {}, mSum = {};
        };
        RestWindow sWindow;

        void startGyro(u64 now)
        {
            if (hidSharedMem == nullptr
                || (sStartTick != 0 && double(now - sStartTick) < kRetrySeconds * kTicksPerSecond))
                return;
            sStartTick = now;
            if (const Result result = HIDUSER_EnableGyroscope(); R_FAILED(result))
            {
                P3DS_LOGW("gyro: cannot start (%08lX)", (unsigned long)result);
                return;
            }
            if (sCountsPerDps == 0.f)
            {
                // Counts for one degree per second, despite its name.
                float counts = 0.f;
                if (R_FAILED(HIDUSER_GetGyroscopeRawToDpsCoefficient(&counts)) || !(counts > 0.f))
                    counts = 14.375f; // what the consoles answer
                sCountsPerDps = counts;
                P3DS_LOGI("gyro: %.3f counts per degree/s", double(counts));

                // Not kept powered behind the HOME Menu, an applet or a closed lid. readGyro() starts it again: the
                // restore hook isn't called on every way back.
                static aptHookCookie cookie;
                aptHook(
                    &cookie,
                    [](APT_HookType hook, void*) {
                        if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP)
                            stopGyro();
                    },
                    nullptr);
            }
            sRunning = true;
            sReadTick = 0;
            sWindow = {};
        }

        // Held still for a second (or lying on a table), what the sensor reads is its own offset.
        void learnRest(const std::array<float, 3>& rate, float seconds)
        {
            bool still = true;
            for (int i = 0; i < 3; ++i)
            {
                sWindow.mMin[i] = sWindow.mSeconds == 0.f ? rate[i] : std::min(sWindow.mMin[i], rate[i]);
                sWindow.mMax[i] = sWindow.mSeconds == 0.f ? rate[i] : std::max(sWindow.mMax[i], rate[i]);
                sWindow.mSum[i] += rate[i] * seconds;
                if (sWindow.mMax[i] - sWindow.mMin[i] > kRestSpread || std::abs(rate[i]) > kRestMax)
                    still = false;
            }
            sWindow.mSeconds += seconds;
            if (still && sWindow.mSeconds < kRestSeconds)
                return;
            if (still)
                for (int i = 0; i < 3; ++i)
                    sRest[i] = sWindow.mSum[i] / sWindow.mSeconds;
            sWindow = {};
        }

        bool isAimed(const ESM::EffectList& effects)
        {
            return std::any_of(effects.mList.begin(), effects.mList.end(), [](const ESM::IndexedENAMstruct& effect) {
                return effect.mData.mRange == ESM::RT_Touch || effect.mData.mRange == ESM::RT_Target;
            });
        }

        // The selected spell, or else the selected magic item, as character.cpp casts them.
        bool isSelectedMagicAimed(const MWWorld::Ptr& player)
        {
            const MWWorld::ESMStore& store = *MWBase::Environment::get().getESMStore();
            const ESM::RefId& spellId = MWBase::Environment::get().getWindowManager()->getSelectedSpell();
            if (!spellId.empty())
            {
                const ESM::Spell* spell = store.get<ESM::Spell>().search(spellId);
                return spell != nullptr && isAimed(spell->mEffects);
            }
            const MWWorld::ContainerStore& inventory = player.getClass().getContainerStore(player);
            const auto selected = inventory.getSelectedEnchantItem();
            if (selected == inventory.end())
                return false;
            const MWWorld::ConstPtr item = *selected;
            const ESM::Enchantment* enchantment
                = store.get<ESM::Enchantment>().search(item.getClass().getEnchantment(item));
            return enchantment != nullptr && isAimed(enchantment->mEffects);
        }
    }

    std::array<float, 3> readGyro()
    {
        const u64 now = svcGetSystemTick();
        if (!sRunning)
            startGyro(now);
        if (!sRunning)
            return {};

        // Every sample since the last frame, not only the newest (hidGyroRead): at 20 frames per second that one
        // alone misses most of a quick movement.
        const u32 newest = std::min<u32>(hidSharedMem[kGyroIndex], kSampleCount - 1);
        const float seconds = sReadTick == 0 ? 0.f : float(double(now - sReadTick) / kTicksPerSecond);
        const u32 count = (newest + kSampleCount - sLastSample) % kSampleCount;
        const u32 first = sLastSample + 1;
        sLastSample = newest;
        sReadTick = now;
        if (count == 0 || seconds == 0.f || seconds > kStaleSeconds
            || double(now - sStartTick) < kSettleSeconds * kTicksPerSecond)
            return {};

        const vu16* samples = reinterpret_cast<const vu16*>(&hidSharedMem[kGyroSamples]);
        std::array<int, 3> sums = {};
        for (u32 i = 0; i < count; ++i)
            for (u32 axis = 0; axis < 3; ++axis)
                sums[axis] += static_cast<s16>(samples[(first + i) % kSampleCount * 3 + axis]);

        std::array<float, 3> rate = {};
        for (int i = 0; i < 3; ++i)
            rate[i] = sums[i] / (sCountsPerDps * count);
        learnRest(rate, seconds);

        for (int i = 0; i < 3; ++i)
            rate[i] -= sRest[i];
        const float speed = std::sqrt(rate[0] * rate[0] + rate[1] * rate[1] + rate[2] * rate[2]);
        if (speed <= kStill)
            return {};
        const float steady = std::min(1.f, (speed - kStill) / (kSteady - kStill));
        const float scale = osg::DegreesToRadians(steady * Settings::input().mGyroAimSensitivity3DS);

        // A sample's axes, by the right-hand rule: the first points left, the second out of the touch screen, the
        // third towards the hinge. libctru names them x, z, y. So + on the second turns the console left, and + on the
        // first tips its far edge down. OpenMW turns right by -x and looks down by y (its default axes).
        return { rate[1] * scale, rate[0] * scale, rate[2] * scale };
    }

    // The modes follow OpenMW-DS's gyro aim (Josh Daniels, GPLv3).
    bool gyroAimAllowed()
    {
        const MWBase::Environment& environment = MWBase::Environment::get();
        if (environment.getStateManager()->getState() != MWBase::StateManager::State_Running
            || environment.getWindowManager()->isGuiMode() || environment.getWorld()->getTimeManager()->isPaused()
            || !environment.getInputManager()->getControlSwitch("playerlooking"))
            return false;

        const int mode = Settings::input().mGyroAim3DS;
        if (mode == GyroAim_Off || mode == GyroAim_Always)
            return mode == GyroAim_Always;

        const MWWorld::Ptr player = environment.getWorld()->getPlayerPtr();
        const MWMechanics::DrawState drawn = player.getClass().getCreatureStats(player).getDrawState();
        if (drawn == MWMechanics::DrawState::Nothing || mode == GyroAim_Drawn)
            return drawn != MWMechanics::DrawState::Nothing;
        if (drawn == MWMechanics::DrawState::Spell)
            return isSelectedMagicAimed(player);

        ESM::RefId weaponType;
        MWMechanics::getActiveWeapon(player, &weaponType);
        const ESM::WeaponType::Class weaponClass = MWMechanics::getWeaponType(weaponType)->mWeaponClass;
        return weaponClass == ESM::WeaponType::Ranged || weaponClass == ESM::WeaponType::Thrown;
    }

    void stopGyro()
    {
        if (!sRunning)
            return;
        HIDUSER_DisableGyroscope();
        sRunning = false;
        sStartTick = 0; // the next start needn't wait
    }
}
