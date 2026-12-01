/**
 * Auto Deafen - Geode Mod for Geometry Dash
 * 
 * Automatically triggers your Discord "Toggle Deafen" global hotkey when reaching
 * a user-configured percentage in a level, and safely undeafens upon death,
 * level reset, or exit.
 */

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <string>
#include <vector>
#include <algorithm>
#include <cctype>

#ifdef GEODE_IS_WINDOWS
#include <windows.h>
#endif

using namespace geode::prelude;

namespace InputHelper {

    WORD getVirtualKeyCode(std::string keyStr) {
        if (keyStr.empty()) return 0;

        std::transform(keyStr.begin(), keyStr.end(), keyStr.begin(), ::toupper);

        if (keyStr.length() >= 2 && keyStr[0] == 'F') {
            try {
                int fNum = std::stoi(keyStr.substr(1));
                if (fNum >= 1 && fNum <= 12) {
                    return static_cast<WORD>(VK_F1 + (fNum - 1));
                }
            } catch (...) {
                return 0;
            }
        }

        if (keyStr.length() == 1) {
            char c = keyStr[0];
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
                return static_cast<WORD>(c);
            }
        }

        return 0;
    }

    void triggerDiscordDeafenHotkey() {
#ifdef GEODE_IS_WINDOWS
        auto mod = Mod::get();
        bool useCtrl = mod->getSettingValue<bool>("use-ctrl");
        bool useShift = mod->getSettingValue<bool>("use-shift");
        bool useAlt = mod->getSettingValue<bool>("use-alt");
        std::string keyStr = mod->getSettingValue<std::string>("keybind");

        WORD mainKey = getVirtualKeyCode(keyStr);
        if (mainKey == 0) {
            log::warn("[AutoDeafen] Invalid keybind configured: '{}'", keyStr);
            return;
        }

        std::vector<INPUT> inputs;

        auto addKeyInput = [&inputs](WORD vk, bool keyUp) {
            INPUT input = {};
            input.type = INPUT_KEYBOARD;
            input.ki.wVk = vk;
            input.ki.wScan = static_cast<WORD>(MapVirtualKeyA(vk, MAPVK_VK_TO_VSC));
            input.ki.dwFlags = keyUp ? KEYEVENTF_KEYUP : 0;
            inputs.push_back(input);
        };

        if (useCtrl)  addKeyInput(VK_LCONTROL, false);
        if (useShift) addKeyInput(VK_LSHIFT, false);
        if (useAlt)   addKeyInput(VK_LMENU, false);

        addKeyInput(mainKey, false);
        addKeyInput(mainKey, true);

        if (useAlt)   addKeyInput(VK_LMENU, true);
        if (useShift) addKeyInput(VK_LSHIFT, true);
        if (useCtrl)  addKeyInput(VK_LCONTROL, true);

        UINT sent = SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
        if (sent != inputs.size()) {
            log::error("[AutoDeafen] Failed to send full input sequence ({}/{})", sent, inputs.size());
        } else {
            log::info("[AutoDeafen] Toggled Discord deafen shortcut.");
        }
#else
        log::warn("[AutoDeafen] OS-level hotkey simulation is currently supported on Windows.");
#endif
    }
}

class $modify(AutoDeafenPlayLayer, PlayLayer) {
    struct Fields {
        bool isCurrentlyDeafened = false;
        bool hasFinishedAttempt = false;
    };

    void setDeafenState(bool shouldDeafen) {
        if (m_fields->isCurrentlyDeafened != shouldDeafen) {
            m_fields->isCurrentlyDeafened = shouldDeafen;
            InputHelper::triggerDiscordDeafenHotkey();
        }
    }

    void updateProgressbar() {
        PlayLayer::updateProgressbar();

        auto mod = Mod::get();
        if (!mod->getSettingValue<bool>("enabled")) {
            return;
        }

        // Do not re-trigger deafen after the player has already died or completed the level
        if (m_fields->hasFinishedAttempt) {
            return;
        }

        bool ignorePractice = mod->getSettingValue<bool>("ignore-practice");
        if (ignorePractice && (m_isPracticeMode || m_isTestMode)) {
            return;
        }

        if (!m_player1 || m_player1->m_isDead || m_hasCompletedLevel) {
            return;
        }

        float currentPercent = this->getCurrentPercent();
        int targetPercent = static_cast<int>(mod->getSettingValue<int64_t>("percentage"));

        if (!m_fields->isCurrentlyDeafened && currentPercent >= static_cast<float>(targetPercent)) {
            log::debug("[AutoDeafen] Reached {}% (Target: {}%). Deafening...", currentPercent, targetPercent);
            setDeafenState(true);
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);

        if (player == m_player1) {
            m_fields->hasFinishedAttempt = true;
            if (m_fields->isCurrentlyDeafened) {
                log::debug("[AutoDeafen] Player died. Undeafening...");
                setDeafenState(false);
            }
        }
    }

    void resetLevel() {
        PlayLayer::resetLevel();

        m_fields->hasFinishedAttempt = false;

        if (m_fields->isCurrentlyDeafened) {
            log::debug("[AutoDeafen] Level reset. Undeafening...");
            setDeafenState(false);
        }
    }

    void levelComplete() {
        m_fields->hasFinishedAttempt = true;

        if (m_fields->isCurrentlyDeafened) {
            log::debug("[AutoDeafen] Level completed! Undeafening...");
            setDeafenState(false);
        }

        PlayLayer::levelComplete();
    }

    void onQuit() {
        m_fields->hasFinishedAttempt = true;

        if (m_fields->isCurrentlyDeafened) {
            log::debug("[AutoDeafen] Quitting level. Undeafening...");
            setDeafenState(false);
        }

        PlayLayer::onQuit();
    }
};
