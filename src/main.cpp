/**
 * Auto Deafen - Geode Mod for Geometry Dash
 * 
 * Automatically triggers your Discord "Toggle Deafen" global hotkey when reaching
 * a user-configured percentage in a level, and safely undeafens upon death,
 * level reset, or exit.
 */

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/EditLevelLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <string>
#include <vector>
#include <algorithm>
#include <cctype>

#ifdef GEODE_IS_WINDOWS
#include <windows.h>
#endif

using namespace geode::prelude;

namespace LevelStorageHelper {

    /**
     * Generates a unique saved-value key for a given level.
     * Uses level ID for online levels and level name for local/editor levels.
     */
    std::string getLevelKey(GJGameLevel* level) {
        if (!level) return "";
        if (level->m_levelID > 0) {
            return fmt::format("level-percent-{}", level->m_levelID.value());
        }
        return fmt::format("local-level-percent-{}", std::string(level->m_levelName));
    }

    /**
     * Returns the effective target percentage for the given level:
     * either the level-specific override if set, or the global mod setting.
     */
    int getEffectiveTargetPercent(GJGameLevel* level) {
        auto mod = Mod::get();
        std::string key = getLevelKey(level);
        if (!key.empty() && mod->hasSavedValue(key)) {
            return static_cast<int>(mod->getSavedValue<int64_t>(key));
        }
        return static_cast<int>(mod->getSettingValue<int64_t>("percentage"));
    }

    bool hasCustomPercent(GJGameLevel* level) {
        std::string key = getLevelKey(level);
        return !key.empty() && Mod::get()->hasSavedValue(key);
    }

    void setCustomPercent(GJGameLevel* level, int percent) {
        std::string key = getLevelKey(level);
        if (!key.empty()) {
            Mod::get()->setSavedValue<int64_t>(key, static_cast<int64_t>(percent));
        }
    }

    void clearCustomPercent(GJGameLevel* level) {
        std::string key = getLevelKey(level);
        if (!key.empty()) {
            Mod::get()->getSaveContainer().erase(key);
        }
    }

    /**
     * Generates a unique saved-value key for enabling/disabling Auto Deafen on a specific level.
     */
    std::string getLevelEnabledKey(GJGameLevel* level) {
        if (!level) return "";
        if (level->m_levelID > 0) {
            return fmt::format("level-enabled-{}", level->m_levelID.value());
        }
        return fmt::format("local-level-enabled-{}", std::string(level->m_levelName));
    }

    /**
     * Returns whether Auto Deafen is enabled for the given level.
     * Defaults to false (OFF) for levels that have not been explicitly enabled.
     */
    bool isLevelEnabled(GJGameLevel* level) {
        auto mod = Mod::get();
        std::string key = getLevelEnabledKey(level);
        if (!key.empty() && mod->hasSavedValue(key)) {
            return mod->getSavedValue<bool>(key);
        }
        return false;
    }

    void setLevelEnabled(GJGameLevel* level, bool enabled) {
        std::string key = getLevelEnabledKey(level);
        if (!key.empty()) {
            Mod::get()->setSavedValue<bool>(key, enabled);
        }
    }
}

/**
 * Custom Geode Popup opened from the Pause Menu to configure a per-level deafen percentage
 * and toggle Auto Deafen on/off for that level.
 */
class LevelDeafenPopup : public geode::Popup {
protected:
    GJGameLevel* m_level = nullptr;
    TextInput* m_percentInput = nullptr;
    CCMenuItemToggler* m_enableToggle = nullptr;
    CCLabelBMFont* m_statusLabel = nullptr;
    bool m_levelEnabled = false;

    bool init(GJGameLevel* level) {
        if (!Popup::init(310.f, 220.f)) return false;

        m_level = level;
        if (!m_level) {
            if (auto pl = PlayLayer::get()) {
                m_level = pl->m_level;
            }
        }

        this->setTitle("Auto Deafen - Level Settings");

        auto winSize = m_mainLayer->getContentSize();
        int currentTarget = LevelStorageHelper::getEffectiveTargetPercent(m_level);
        bool isCustom = LevelStorageHelper::hasCustomPercent(m_level);
        m_levelEnabled = LevelStorageHelper::isLevelEnabled(m_level);

        // Status subtitle showing whether this level uses a custom value or the global default
        std::string statusText = isCustom
            ? fmt::format("Custom for this level: {}%", currentTarget)
            : fmt::format("Using global default: {}%", currentTarget);

        m_statusLabel = CCLabelBMFont::create(statusText.c_str(), "goldFont.fnt");
        m_statusLabel->setScale(0.52f);
        m_statusLabel->setPosition({ winSize.width / 2, winSize.height - 54.f });
        m_mainLayer->addChild(m_statusLabel);

        // Per-level Enable/Disable checkbox (defaults to OFF)
        auto toggleMenu = CCMenu::create();
        toggleMenu->setPosition({ winSize.width / 2, winSize.height - 84.f });
        m_mainLayer->addChild(toggleMenu);

        auto onSpr = CCSprite::createWithSpriteFrameName("GJ_checkOn_001.png");
        auto offSpr = CCSprite::createWithSpriteFrameName("GJ_checkOff_001.png");
        m_enableToggle = CCMenuItemToggler::create(
            offSpr,
            onSpr,
            this,
            menu_selector(LevelDeafenPopup::onToggleLevelEnabled)
        );
        if (m_enableToggle) {
            // Sync toggle visual state so m_enableToggle->isToggled() matches m_levelEnabled
            if (m_enableToggle->isToggled() != m_levelEnabled) {
                m_enableToggle->toggle(m_levelEnabled);
            }
            m_enableToggle->setScale(0.85f);
            m_enableToggle->setPosition({ -58.f, 0.f });
            toggleMenu->addChild(m_enableToggle);
        }

        auto toggleLabel = CCLabelBMFont::create("Enable for Level", "bigFont.fnt");
        toggleLabel->setScale(0.42f);
        toggleLabel->setAnchorPoint({ 0.f, 0.5f });
        toggleLabel->setPosition({ -34.f, 0.f });
        toggleMenu->addChild(toggleLabel);

        // Numeric input field (1 - 99)
        m_percentInput = TextInput::create(110.f, "1 - 99", "bigFont.fnt");
        m_percentInput->setFilter("0123456789");
        m_percentInput->setMaxCharCount(2);
        m_percentInput->setString(fmt::format("{}", currentTarget));
        m_percentInput->setPosition({ winSize.width / 2, winSize.height / 2 - 12.f });
        m_mainLayer->addChild(m_percentInput);

        auto percentSign = CCLabelBMFont::create("%", "bigFont.fnt");
        percentSign->setScale(0.7f);
        percentSign->setPosition({ winSize.width / 2 + 72.f, winSize.height / 2 - 12.f });
        m_mainLayer->addChild(percentSign);

        // Button menu at the bottom of the popup
        auto btnMenu = CCMenu::create();
        btnMenu->setPosition({ winSize.width / 2, 34.f });
        m_mainLayer->addChild(btnMenu);

        // Save button
        auto saveSpr = ButtonSprite::create("Save", "goldFont.fnt", "GJ_button_01.png", 0.8f);
        auto saveBtn = CCMenuItemSpriteExtra::create(saveSpr, this, menu_selector(LevelDeafenPopup::onSave));
        saveBtn->setPosition({ -60.f, 0.f });
        btnMenu->addChild(saveBtn);

        // Reset to Global Default button
        auto resetSpr = ButtonSprite::create("Reset Default", "goldFont.fnt", "GJ_button_06.png", 0.7f);
        auto resetBtn = CCMenuItemSpriteExtra::create(resetSpr, this, menu_selector(LevelDeafenPopup::onResetDefault));
        resetBtn->setPosition({ 60.f, 0.f });
        btnMenu->addChild(resetBtn);

        return true;
    }

    void onToggleLevelEnabled(CCObject*) {
        // CCMenuItemToggler already flips isToggled() to the new state before calling this handler
        m_levelEnabled = m_enableToggle ? m_enableToggle->isToggled() : !m_levelEnabled;
    }

    void onSave(CCObject*) {
        if (!m_level) {
            this->onClose(nullptr);
            return;
        }

        // Sync directly from m_levelEnabled / isToggled() without inverting
        bool nextEnabled = m_enableToggle ? m_enableToggle->isToggled() : m_levelEnabled;
        m_levelEnabled = nextEnabled;
        LevelStorageHelper::setLevelEnabled(m_level, nextEnabled);

        std::string text = m_percentInput ? m_percentInput->getString() : "";
        int val = 50;
        try {
            if (!text.empty()) {
                val = std::stoi(text);
            }
        } catch (...) {
            val = 50;
        }

        // Clamp safely between 1% and 99%
        val = std::clamp(val, 1, 99);
        LevelStorageHelper::setCustomPercent(m_level, val);

        Notification::create(
            fmt::format(
                "Saved: {}% ({})",
                val,
                nextEnabled ? "Enabled for level" : "Disabled for level"
            ),
            NotificationIcon::Success
        )->show();

        this->onClose(nullptr);
    }

    void onResetDefault(CCObject*) {
        if (m_level) {
            LevelStorageHelper::clearCustomPercent(m_level);
            LevelStorageHelper::setLevelEnabled(m_level, false);
        }

        int globalVal = static_cast<int>(Mod::get()->getSettingValue<int64_t>("percentage"));
        Notification::create(
            fmt::format("Reset to {}% (Level toggle: OFF)", globalVal),
            NotificationIcon::Info
        )->show();

        this->onClose(nullptr);
    }

public:
    static LevelDeafenPopup* create(GJGameLevel* level = nullptr) {
        auto ret = new LevelDeafenPopup();
        if (ret && ret->init(level)) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }
};

/**
 * Helper to create a guaranteed-valid button sprite using a globally loaded GD texture.
 */
CCMenuItemSpriteExtra* createAutoDeafenButton(CCObject* target, SEL_MenuHandler callback) {
    auto btnSpr = CircleButtonSprite::createWithSpriteFrameName(
        "GJ_optionsBtn_001.png",
        1.f,
        CircleBaseColor::Blue,
        CircleBaseSize::MediumAlt
    );
    if (!btnSpr) {
        // Ultra-safe fallback using ButtonSprite if sprite frame lookup ever fails
        auto fallbackSpr = ButtonSprite::create("Deafen %", "goldFont.fnt", "GJ_button_05.png", 0.6f);
        return CCMenuItemSpriteExtra::create(fallbackSpr, target, callback);
    }
    btnSpr->setScale(0.75f);
    return CCMenuItemSpriteExtra::create(btnSpr, target, callback);
}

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
        bool hasDeafenedThisAttempt = false;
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

        // Respect per-level toggle (defaults to OFF)
        if (!LevelStorageHelper::isLevelEnabled(m_level)) {
            return;
        }

        // Only allow deafening once per attempt (prevents re-deafening on the level complete screen)
        if (m_fields->hasDeafenedThisAttempt) {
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
        int targetPercent = LevelStorageHelper::getEffectiveTargetPercent(m_level);

        if (!m_fields->isCurrentlyDeafened && currentPercent >= static_cast<float>(targetPercent)) {
            log::debug("[AutoDeafen] Reached {}% (Target: {}%). Deafening...", currentPercent, targetPercent);
            m_fields->hasDeafenedThisAttempt = true;
            setDeafenState(true);
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);

        if (player == m_player1 && m_fields->isCurrentlyDeafened) {
            log::debug("[AutoDeafen] Player died. Undeafening...");
            setDeafenState(false);
        }
    }

    void resetLevel() {
        PlayLayer::resetLevel();

        m_fields->hasDeafenedThisAttempt = false;

        if (m_fields->isCurrentlyDeafened) {
            log::debug("[AutoDeafen] Level reset. Undeafening...");
            setDeafenState(false);
        }
    }

    void levelComplete() {
        if (m_fields->isCurrentlyDeafened) {
            log::debug("[AutoDeafen] Level completed! Undeafening...");
            setDeafenState(false);
        }

        PlayLayer::levelComplete();
    }

    void onQuit() {
        if (m_fields->isCurrentlyDeafened) {
            log::debug("[AutoDeafen] Quitting level. Undeafening...");
            setDeafenState(false);
        }

        PlayLayer::onQuit();
    }
};

/**
 * Hooks into PauseLayer to add a quick-access button on the right-side menu
 * so players can configure a custom deafen percentage per level.
 */
class $modify(AutoDeafenPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto deafenBtn = createAutoDeafenButton(
            this,
            menu_selector(AutoDeafenPauseLayer::onOpenDeafenPopup)
        );
        deafenBtn->setID("auto-deafen-level-btn"_spr);

        // 1. Try Node IDs "right-button-menu" first if available
        if (auto rightMenu = this->getChildByID("right-button-menu")) {
            rightMenu->addChild(deafenBtn);
            rightMenu->updateLayout();
            return;
        }

        // 2. Fallback: create our own right-side menu so it works even without Node IDs installed
        auto winSize = CCDirector::sharedDirector()->getWinSize();
        auto fallbackMenu = CCMenu::create();
        fallbackMenu->setPosition({ winSize.width - 36.f, winSize.height / 2.f - 45.f });
        fallbackMenu->addChild(deafenBtn);
        this->addChild(fallbackMenu, 10);
    }

    void onOpenDeafenPopup(CCObject*) {
        if (auto popup = LevelDeafenPopup::create()) {
            popup->show();
        }
    }
};

/**
 * Also adds the per-level Auto Deafen button to the Level Info screen (online levels).
 */
class $modify(AutoDeafenLevelInfoLayer, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;

        auto deafenBtn = createAutoDeafenButton(
            this,
            menu_selector(AutoDeafenLevelInfoLayer::onOpenDeafenPopup)
        );
        deafenBtn->setID("auto-deafen-info-btn"_spr);

        if (auto leftMenu = this->getChildByID("left-side-menu")) {
            leftMenu->addChild(deafenBtn);
            leftMenu->updateLayout();
        } else {
            auto winSize = CCDirector::sharedDirector()->getWinSize();
            auto menu = CCMenu::create();
            menu->setPosition({ 32.f, winSize.height / 2.f - 60.f });
            menu->addChild(deafenBtn);
            this->addChild(menu, 10);
        }

        return true;
    }

    void onOpenDeafenPopup(CCObject*) {
        if (auto popup = LevelDeafenPopup::create(this->m_level)) {
            popup->show();
        }
    }
};

/**
 * Also adds the per-level Auto Deafen button to the Edit/Local Level screen.
 */
class $modify(AutoDeafenEditLevelLayer, EditLevelLayer) {
    bool init(GJGameLevel* level) {
        if (!EditLevelLayer::init(level)) return false;

        auto deafenBtn = createAutoDeafenButton(
            this,
            menu_selector(AutoDeafenEditLevelLayer::onOpenDeafenPopup)
        );
        deafenBtn->setID("auto-deafen-edit-btn"_spr);

        if (auto leftMenu = this->getChildByID("level-actions-menu")) {
            leftMenu->addChild(deafenBtn);
            leftMenu->updateLayout();
        } else {
            auto winSize = CCDirector::sharedDirector()->getWinSize();
            auto menu = CCMenu::create();
            menu->setPosition({ 32.f, winSize.height / 2.f - 60.f });
            menu->addChild(deafenBtn);
            this->addChild(menu, 10);
        }

        return true;
    }

    void onOpenDeafenPopup(CCObject*) {
        if (auto popup = LevelDeafenPopup::create(this->m_level)) {
            popup->show();
        }
    }
};
