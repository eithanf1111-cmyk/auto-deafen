/**
 * Auto Deafen - Geode Mod for Geometry Dash (2.2091+)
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

/**
 * Helper namespace to handle OS-level virtual key resolution and input simulation.
 */
namespace InputHelper {

    /**
     * Converts a user-configured key string (e.g., "D", "F9", "1") into a Windows Virtual-Key code.
     */
    WORD getVirtualKeyCode(std::string keyStr) {
        if (keyStr.empty()) return 0;

        // Normalize to uppercase
        std::transform(keyStr.begin(), keyStr.end(), keyStr.begin(), ::toupper);

        // Handle Function keys F1 - F12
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

        // Handle single alphanumeric characters (A-Z, 0-9)
        if (keyStr.length() == 1) {
            char c = keyStr[0];
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
                return static_cast<WORD>(c);
            }
        }

        return 0;
    }

    /**
     * Simulates pressing and releasing the configured key combination using Windows SendInput.
     * Note: Discord requires global keybinds to be registered in Discord Settings -> Keybinds.
     */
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

        // 1. Press modifiers down
        if (useCtrl)  addKeyInput(VK_LCONTROL, false);
        if (useShift) addKeyInput(VK_LSHIFT, false);
        if (useAlt)   addKeyInput(VK_LMENU, false);

        // 2. Press and release main key
        addKeyInput(mainKey, false);
        addKeyInput(mainKey, true);

        // 3. Release modifiers in reverse order
        if (useAlt)   addKeyInput(VK_LMENU, true);
        if (useShift) addKeyInput(VK_LSHIFT, true);
        if (useCtrl)  addKeyInput(VK_LCONTROL, true);

        // Dispatch atomic input sequence to Windows OS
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

/**
 * Hooks into Geometry Dash's PlayLayer to monitor real-time level progress and player state.
 */
class $modify(AutoDeafenPlayLayer, PlayLayer) {
    struct Fields {
        bool isCurrentlyDeafened = false;
    };

    /**
     * Safely sets the deafen state, ensuring we only fire the toggle hotkey
     * when transitioning from undeafened -> deafened or vice versa.
     */
    void setDeafenState(bool shouldDeafen) {
        if (m_fields->isCurrentlyDeafened != shouldDeafen) {
            m_fields->isCurrentlyDeafened = shouldDeafen;
            InputHelper::triggerDiscordDeafenHotkey();
        }
    }

    /**
     * Called every frame during gameplay to update the progress bar.
     */
    void updateProgressbar() {
        PlayLayer::updateProgressbar();

        auto mod = Mod::get();
        if (!mod->getSettingValue<bool>("enabled")) {
            return;
        }

        // Ignore Practice Mode or StartPos Testmode if configured
        bool ignorePractice = mod->getSettingValue<bool>("ignore-practice");
        if (ignorePractice && (m_isPracticeMode || m_isTestMode)) {
            return;
        }

        // Ignore if player is already dead or has completed the level
        if (!m_player1 || m_player1->m_isDead || m_hasCompletedLevel) {
            return;
        }

        // Get current percentage (0.0f to 100.0f)
        float currentPercent = this->getCurrentPercent();
        int targetPercent = static_cast<int>(mod->getSettingValue<int64_t>("percentage"));

        // Trigger deafen once the player reaches or passes the target percentage
        if (!m_fields->isCurrentlyDeafened && currentPercent >= static_cast<float>(targetPercent)) {
            log::debug("[AutoDeafen] Reached {}% (Target: {}%). Deafening...", currentPercent, targetPercent);
            setDeafenState(true);
        }
    }

    /**
     * Called when the player dies. Immediately undeafens if currently deafened.
     */
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);

        // Ensure it's the actual player dying and not an anti-cheat dummy check
        if (player == m_player1 && m_fields->isCurrentlyDeafened) {
            log::debug("[AutoDeafen] Player died. Undeafening...");
            setDeafenState(false);
        }
    }

    /**
     * Called when the level resets (e.g., restarting from pause menu or after death).
     */
    void resetLevel() {
        PlayLayer::resetLevel();

        if (m_fields->isCurrentlyDeafened) {
            log::debug("[AutoDeafen] Level reset. Undeafening...");
            setDeafenState(false);
        }
    }

    /**
     * Called when the player completes the level.
     */
    void levelComplete() {
        PlayLayer::levelComplete();

        if (m_fields->isCurrentlyDeafened) {
            log::debug("[AutoDeafen] Level completed! Undeafening...");
            setDeafenState(false);
        }
    }

    /**
     * Called when exiting the level back to the menu.
     */
    void onQuit() {
        if (m_fields->isCurrentlyDeafened) {
            log::debug("[AutoDeafen] Quitting level. Undeafening...");
            setDeafenState(false);
        }

        PlayLayer::onQuit();
    }
};

