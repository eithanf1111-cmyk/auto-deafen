/**
 * Auto Deafen - Geode Mod for Geometry Dash
 *
 * Automatically triggers your Discord "Toggle Deafen" global hotkey when reaching
 * a user-configured percentage (including decimals) in a level, and safely
 * undeafens upon death, level reset, or exit.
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
#include <cmath>

#ifdef GEODE_IS_WINDOWS
#include <windows.h>
#endif

using namespace geode::prelude;

namespace LevelStorageHelper {

    std::string formatPercent(double value) {
        double rounded = std::round(value * 100.0) / 100.0;
        if (std::fabs(rounded - std::round(rounded)) < 0.001) {
            return fmt::format("{}", static_cast<int>(std::round(rounded)));
        }
        std::string s = fmt::format("{:.2f}", rounded);
        while (!s.empty() && s.back() == '0') {
            s.pop_back();
        }
        if (!s.empty() && s.back() == '.') {
            s.pop_back();
        }
        return s;
    }

    std::string getLevelKey(GJGameLevel* level) {
        if (!level) return "";
        if (level->m_levelID > 0) {
            return fmt::format("level-percent-{}", level->m_levelID.value());
        }
        return fmt::format("local-level-percent-{}", std::string(level->m_levelName));
    }

    double getEffectiveTargetPercent(GJGameLevel* level) {
        auto mod = Mod::get();
        std::string key = getLevelKey(level);
        if (!key.empty() && mod->hasSavedValue(key)) {
            return mod->getSavedValue<double>(key);
        }
        return mod->getSettingValue<double>("percentage");
    }

    bool hasCustomPercent(GJGameLevel* level) {
        std::string key = getLevelKey(level);
        return !key.empty() && Mod::get()->hasSavedValue(key);
    }

    void setCustomPercent(GJGameLevel* level, double percent) {
        std::string key = getLevelKey(level);
        if (!key.empty()) {
            Mod::get()->setSavedValue<double>(key, percent);
        }
    }

    void clearCustomPercent(GJGameLevel* level) {
        std::string key = getLevelKey(level);
        if (!key.empty()) {
            Mod::get()->getSaveContainer().erase(key);
        }
    }

    std::string getLevelEnabledKey(GJGameLevel* level) {
        if (!level) return "";
        if (level->m_levelID > 0) {
            return fmt::format("level-enabled-{}", level->m_levelID.value());
        }
        return fmt::format("local-level-enabled-{}", std::string(level->m_levelName));
    }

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
        double currentTarget = LevelStorageHelper::getEffectiveTargetPercent(m_level);
        bool isCustom = LevelStorageHelper::hasCustomPercent(m_level);
        m_levelEnabled = LevelStorageHelper::isLevelEnabled(m_level);

        std::string formattedTarget = LevelStorageHelper::formatPercent(currentTarget);
        std::string statusText = isCustom
            ? fmt::format("Custom for this level: {}%", formattedTarget)
            : fmt::format("Using global default: {}%", formattedTarget);

        m_statusLabel = CCLabelBMFont::create(statusText.c_str(), "goldFont.fnt");
        m_statusLabel->setScale(0.52f);
        m_statusLabel->setPosition({ winSize.width / 2, winSize.height - 54.f });
        m_mainLayer->addChild(m_statusLabel);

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

        m_percentInput = TextInput::create(120.f, "0.01 - 99.99", "bigFont.fnt");
        m_percentInput->setFilter("0123456789.");
        m_percentInput->setMaxCharCount(5);
        m_percentInput->setString(formattedTarget);
        m_percentInput->setPosition({ winSize.width / 2, winSize.height / 2 - 12.f });
        m_mainLayer->addChild(m_percentInput);

        auto percentSign = CCLabelBMFont::create("%", "bigFont.fnt");
        percentSign->setScale(0.7f);
        percentSign->setPosition({ winSize.width / 2 + 76.f, winSize.height / 2 - 12.f });
        m_mainLayer->addChild(percentSign);

        auto btnMenu = CCMenu::create();
        btnMenu->setPosition({ winSize.width / 2, 34.f });
        m_mainLayer->addChild(btnMenu);

        auto saveSpr = ButtonSprite::create("Save", "goldFont.fnt", "GJ_button_01.png", 0.8f);
        auto saveBtn = CCMenuItemSpriteExtra::create(saveSpr, this, menu_selector(LevelDeafenPopup::onSave));
        saveBtn->setPosition({ -60.f, 0.f });
        btnMenu->addChild(saveBtn);

        auto resetSpr = ButtonSprite::create("Reset Default", "goldFont.fnt", "GJ_button_06.png", 0.7f);
        auto resetBtn = CCMenuItemSpriteExtra::create(resetSpr, this, menu_selector(LevelDeafenPopup::onResetDefault));
        resetBtn->setPosition({ 60.f, 0.f });
        btnMenu->addChild(resetBtn);

        return true;
    }

    void onToggleLevelEnabled(CCObject*) {
        m_levelEnabled = m_enableToggle ? m_enableToggle->isToggled() : !m_levelEnabled;
    }

    void onSave(CCObject*) {
        if (!m_level) {
            this->onClose(nullptr);
            return;
        }

        bool nextEnabled = m_enableToggle ? m_enableToggle->isToggled() : m_levelEnabled;
        m_levelEnabled = nextEnabled;
        LevelStorageHelper::setLevelEnabled(m_level, nextEnabled);

        std::string text = m_percentInput ? m_percentInput->getString() : "";
        double val = 50.0;
        try {
            if (!text.empty() && text != ".") {
                val = std::stod(text);
            }
        } catch (...) {
            val = 50.0;
        }

        val = std::clamp(val, 0.01, 99.99);
        val = std::round(val * 100.0) / 100.0;
        LevelStorageHelper::setCustomPercent(m_level, val);

        Notification::create(
            fmt::format(
                "Saved: {}% ({})",
                LevelStorageHelper::formatPercent(val),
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

        double globalVal = Mod::get()->getSettingValue<double>("percentage");
        Notification::create(
            fmt::format("Reset to {}% (Level toggle: OFF)", LevelStorageHelper::formatPercent(globalVal)),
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

CCMenuItemSpriteExtra* createAutoDeafenButton(CCObject* target, SEL_MenuHandler callback) {
    auto btnSpr = CircleButtonSprite::createWithSpriteFrameName(
        "GJ_optionsBtn_001.png",
        1.f,
        CircleBaseColor::Blue,
        CircleBaseSize::MediumAlt
    );
    if (!btnSpr) {
        auto fallbackSpr = ButtonSprite::create("Deafen %", "goldFont.fnt", "GJ_button_05.png", 0.6f);
        return CCMenuItemSpriteExtra::create(fallbackSpr, target, callback);
    }
    btnSpr->setScale(0.75f);
    return CCMenuItemSpriteExtra::create(btnSpr, target, callback);
}

namespace InputHelper {

    WORD getVirtualKeyCode(std::string keyStr) {
        if (keyStr.empty()) return 0;

        if (keyStr != " ") {
            while (!keyStr.empty() && std::isspace(static_cast<unsigned char>(keyStr.front()))) {
                keyStr.erase(keyStr.begin());
            }
            while (!keyStr.empty() && std::isspace(static_cast<unsigned char>(keyStr.back()))) {
                keyStr.pop_back();
            }
        }
        if (keyStr.empty()) return 0;

        if (keyStr == "\xC3\x97") return VK_MULTIPLY; // ×
        if (keyStr == "\xC3\xB7") return VK_DIVIDE;   // ÷

        std::string upper = keyStr;
        std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) {
            return static_cast<char>(std::toupper(c));
        });

        if (upper.length() >= 2 && upper.length() <= 3 && upper[0] == 'F') {
            bool allDigits = std::all_of(upper.begin() + 1, upper.end(), [](unsigned char c) {
                return std::isdigit(c) != 0;
            });
            if (allDigits) {
                try {
                    int fNum = std::stoi(upper.substr(1));
                    if (fNum >= 1 && fNum <= 24) {
                        return static_cast<WORD>(VK_F1 + (fNum - 1));
                    }
                } catch (...) {
                    return 0;
                }
            }
        }

        if (upper.length() == 1) {
            unsigned char c = static_cast<unsigned char>(upper[0]);
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
                return static_cast<WORD>(c);
            }

            switch (c) {
                case '!':  return '1';
                case '@':  return '2';
                case '#':  return '3';
                case '$':  return '4';
                case '%':  return '5';
                case '^':  return '6';
                case '&':  return '7';
                case '*':  return '8';
                case '(':  return '9';
                case ')':  return '0';

                case ';':
                case ':':  return VK_OEM_1;
                case '=':
                case '+':  return VK_OEM_PLUS;
                case ',':
                case '<':  return VK_OEM_COMMA;
                case '-':
                case '_':  return VK_OEM_MINUS;
                case '.':
                case '>':  return VK_OEM_PERIOD;
                case '/':
                case '?':  return VK_OEM_2;
                case '`':
                case '~':  return VK_OEM_3;
                case '[':
                case '{':  return VK_OEM_4;
                case '\\':
                case '|':  return VK_OEM_5;
                case ']':
                case '}':  return VK_OEM_6;
                case '\'':
                case '"':  return VK_OEM_7;
                case ' ':  return VK_SPACE;
                default:   break;
            }
        }

        if (upper == "SPACE" || upper == "SPACEBAR") return VK_SPACE;
        if (upper == "ENTER" || upper == "RETURN")   return VK_RETURN;
        if (upper == "TAB")                          return VK_TAB;
        if (upper == "BACKSPACE" || upper == "BKSP") return VK_BACK;
        if (upper == "ESC" || upper == "ESCAPE")     return VK_ESCAPE;
        if (upper == "CAPS" || upper == "CAPSLOCK")  return VK_CAPITAL;
        if (upper == "PAUSE" || upper == "BREAK")    return VK_PAUSE;
        if (upper == "PRTSC" || upper == "PRINTSCREEN" || upper == "PRINT") return VK_SNAPSHOT;
        if (upper == "NUMLOCK")                      return VK_NUMLOCK;
        if (upper == "SCROLLLOCK" || upper == "SCROLL") return VK_SCROLL;

        if (upper == "INS" || upper == "INSERT")     return VK_INSERT;
        if (upper == "DEL" || upper == "DELETE")     return VK_DELETE;
        if (upper == "HOME")                         return VK_HOME;
        if (upper == "END")                          return VK_END;
        if (upper == "PGUP" || upper == "PAGEUP")    return VK_PRIOR;
        if (upper == "PGDN" || upper == "PAGEDOWN")  return VK_NEXT;

        if (upper == "UP" || upper == "ARROWUP")       return VK_UP;
        if (upper == "DOWN" || upper == "ARROWDOWN")   return VK_DOWN;
        if (upper == "LEFT" || upper == "ARROWLEFT")   return VK_LEFT;
        if (upper == "RIGHT" || upper == "ARROWRIGHT") return VK_RIGHT;

        if (upper == "NUM0" || upper == "NUMPAD0") return VK_NUMPAD0;
        if (upper == "NUM1" || upper == "NUMPAD1") return VK_NUMPAD1;
        if (upper == "NUM2" || upper == "NUMPAD2") return VK_NUMPAD2;
        if (upper == "NUM3" || upper == "NUMPAD3") return VK_NUMPAD3;
        if (upper == "NUM4" || upper == "NUMPAD4") return VK_NUMPAD4;
        if (upper == "NUM5" || upper == "NUMPAD5") return VK_NUMPAD5;
        if (upper == "NUM6" || upper == "NUMPAD6") return VK_NUMPAD6;
        if (upper == "NUM7" || upper == "NUMPAD7") return VK_NUMPAD7;
        if (upper == "NUM8" || upper == "NUMPAD8") return VK_NUMPAD8;
        if (upper == "NUM9" || upper == "NUMPAD9") return VK_NUMPAD9;
        if (upper == "NUMMUL" || upper == "NUMPADMUL" || upper == "NUM*" || upper == "MULTIPLY") return VK_MULTIPLY;
        if (upper == "NUMADD" || upper == "NUMPADADD" || upper == "NUM+" || upper == "ADD")      return VK_ADD;
        if (upper == "NUMSUB" || upper == "NUMPADSUB" || upper == "NUM-" || upper == "SUBTRACT") return VK_SUBTRACT;
        if (upper == "NUMDOT" || upper == "NUMPADDOT" || upper == "NUMDECIMAL")                   return VK_DECIMAL;
        if (upper == "NUMDIV" || upper == "NUMPADDIV" || upper == "NUM/" || upper == "DIVIDE")   return VK_DIVIDE;
        if (upper == "NUMENTER" || upper == "NUMPADENTER")                                        return VK_RETURN;

        if (upper == "MINUS" || upper == "DASH" || upper == "UNDERSCORE") return VK_OEM_MINUS;
        if (upper == "EQUALS" || upper == "EQUAL" || upper == "PLUS")     return VK_OEM_PLUS;
        if (upper == "LBRACKET" || upper == "OPENBRACKET")                return VK_OEM_4;
        if (upper == "RBRACKET" || upper == "CLOSEBRACKET")               return VK_OEM_6;
        if (upper == "BACKSLASH" || upper == "PIPE")                      return VK_OEM_5;
        if (upper == "SEMICOLON" || upper == "COLON")                     return VK_OEM_1;
        if (upper == "APOSTROPHE" || upper == "QUOTE" || upper == "DOUBLEQUOTE") return VK_OEM_7;
        if (upper == "COMMA")                                             return VK_OEM_COMMA;
        if (upper == "PERIOD" || upper == "DOT")                          return VK_OEM_PERIOD;
        if (upper == "SLASH" || upper == "QUESTION")                      return VK_OEM_2;
        if (upper == "GRAVE" || upper == "TILDE")                         return VK_OEM_3;
        if (upper == "EXCLAMATION" || upper == "BANG")                    return '1';
        if (upper == "AT")                                                return '2';
        if (upper == "HASH" || upper == "POUND")                          return '3';
        if (upper == "DOLLAR")                                            return '4';
        if (upper == "PERCENT")                                           return '5';
        if (upper == "CARET")                                             return '6';
        if (upper == "AMPERSAND")                                         return '7';
        if (upper == "ASTERISK")                                          return '8';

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

        if (!LevelStorageHelper::isLevelEnabled(m_level)) {
            return;
        }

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

        double currentPercent = static_cast<double>(this->getCurrentPercent());
        double targetPercent = LevelStorageHelper::getEffectiveTargetPercent(m_level);

        if (!m_fields->isCurrentlyDeafened && currentPercent >= targetPercent) {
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

class $modify(AutoDeafenPauseLayer, PauseLayer) {
    struct Fields {
        CCNode* deafenContainer = nullptr;
        CCNode* rightMenuParent = nullptr;
        CCNode* centerMenu = nullptr;
    };

    void customSetup() {
        PauseLayer::customSetup();

        // Defer by 1 frame so Geode Node IDs and all other mods finish placing their pause buttons first.
        Ref<AutoDeafenPauseLayer> self = this;
        Loader::get()->queueInMainThread([self]() {
            if (!self || !self->getParent()) return;

            auto winSize = CCDirector::sharedDirector()->getWinSize();
            float rightColumnX = winSize.width - 32.f;
            float lowestRightY = winSize.height - 32.f;
            bool foundRightButton = false;

            // Inspect all CCMenu children on PauseLayer to:
            // 1) Locate the main center button menu (which GD hides when the vanilla Hide UI eye button is pressed)
            // 2) Find the lowest existing button in the right-side column so we never overlap other mods
            for (auto* child : CCArrayExt<CCNode*>(self->getChildren())) {
                auto* menu = typeinfo_cast<CCMenu*>(child);
                if (!menu) continue;

                for (auto* item : CCArrayExt<CCNode*>(menu->getChildren())) {
                    if (!item->isVisible()) continue;
                    auto worldPos = menu->convertToWorldSpace(item->getPosition());

                    // Detect the center pause menu (Play / Practice / Restart buttons)
                    if (!self->m_fields->centerMenu &&
                        std::fabs(worldPos.x - winSize.width * 0.5f) < 100.f &&
                        std::fabs(worldPos.y - winSize.height * 0.5f) < 100.f) {
                        self->m_fields->centerMenu = menu;
                    }

                    // Track the lowest button in the right-hand column
                    if (worldPos.x > winSize.width - 70.f && worldPos.y > 60.f) {
                        if (!foundRightButton || worldPos.y < lowestRightY) {
                            lowestRightY = worldPos.y;
                            rightColumnX = worldPos.x;
                            foundRightButton = true;
                        }
                    }
                }
            }

            if (auto idCenter = self->getChildByID("center-button-menu")) {
                self->m_fields->centerMenu = idCenter;
            }

            auto deafenBtn = createAutoDeafenButton(
                self,
                menu_selector(AutoDeafenPauseLayer::onOpenDeafenPopup)
            );
            deafenBtn->setID("auto-deafen-level-btn"_spr);

            if (auto rightMenu = self->getChildByID("right-button-menu")) {
                rightMenu->addChild(deafenBtn);
                rightMenu->updateLayout();
                self->m_fields->rightMenuParent = rightMenu;
                self->m_fields->deafenContainer = deafenBtn;
            } else {
                float targetY = foundRightButton ? std::max(75.f, lowestRightY - 42.f) : (winSize.height - 235.f);
                auto fallbackMenu = CCMenu::create();
                fallbackMenu->setID("auto-deafen-pause-menu"_spr);
                fallbackMenu->setPosition({ rightColumnX, targetY });
                fallbackMenu->addChild(deafenBtn);
                self->addChild(fallbackMenu, 10);
                self->m_fields->deafenContainer = fallbackMenu;
            }

            self->schedule(schedule_selector(AutoDeafenPauseLayer::syncMenuVisibility));
        });
    }

    void syncMenuVisibility(float) {
        if (!m_fields->deafenContainer || !m_fields->centerMenu) return;

        bool uiVisible = m_fields->centerMenu->isVisible();
        if (m_fields->deafenContainer->isVisible() != uiVisible) {
            m_fields->deafenContainer->setVisible(uiVisible);
            if (m_fields->rightMenuParent) {
                m_fields->rightMenuParent->updateLayout();
            }
        }
    }

    void onOpenDeafenPopup(CCObject*) {
        if (m_fields->centerMenu && !m_fields->centerMenu->isVisible()) return;
        if (auto popup = LevelDeafenPopup::create()) {
            popup->show();
        }
    }
};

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
