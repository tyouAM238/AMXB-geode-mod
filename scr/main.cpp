#include <Geode/modify/EndLevelLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <cmath>
#include "Macro.hpp"

using namespace geode::prelude;

namespace {
    constexpr char const* BTN_TAG_ID = "amecmods-floating-btn";
    constexpr char const* POS_X_KEY = "floating-btn-x";
    constexpr char const* POS_Y_KEY = "floating-btn-y";

    class SavedMacrosPopup : public geode::Popup {
    protected:
        bool init() override {
            if (!Popup::init(370.f, 245.f)) return false;
            this->setTitle("Saved Macros");

            auto entries = automacro::listSavedMacros();
            auto size = m_mainLayer->getContentSize();

            auto infoLbl = CCLabelBMFont::create(
                entries.empty() ? "Folder macros/ is empty." :
                ("macros/ (" + std::to_string(entries.size()) + " macros)").c_str(),
                "chatFont.fnt"
            );
            infoLbl->setScale(0.62f);
            infoLbl->setPosition({size.width / 2.f, size.height - 42.f});
            m_mainLayer->addChild(infoLbl);

            auto listMenu = CCMenu::create();
            listMenu->setPosition({0.f, 0.f});
            m_mainLayer->addChild(listMenu);

            size_t maxShow = std::min<size_t>(entries.size(), 6);
            for (size_t i = 0; i < maxShow; ++i) {
                auto const& item = entries[i];
                float y = size.height - 70.f - static_cast<float>(i) * 24.f;
                std::string text = item.fileName + " [ID:" + std::to_string(item.levelId) + "]";
                auto lbl = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
                lbl->setScale(0.35f);

                auto btn = CCMenuItemLabel::create(lbl, this, menu_selector(SavedMacrosPopup::onPick));
                btn->setTag(static_cast<int>(i));
                btn->setPosition({size.width / 2.f, y});
                listMenu->addChild(btn);
                m_entries.push_back(item);
            }
            return true;
        }

        void onPick(CCObject* sender) {
            auto node = typeinfo_cast<CCNode*>(sender);
            if (!node) return;
            size_t idx = static_cast<size_t>(node->getTag());
            if (idx >= m_entries.size()) return;
            automacro::loadMacroEntry(m_entries[idx], automacro::settingBool("auto-playback", true));
            this->onClose(nullptr);
        }

    private:
        std::vector<automacro::MacroEntry> m_entries;
    };

    class ModMenuPopup : public geode::Popup {
    protected:
        bool init() override {
            if (!Popup::init(320.f, 205.f)) return false;
            this->setTitle("AMECmods");

            auto const& s = automacro::state();
            auto size = m_mainLayer->getContentSize();

            std::string info = "Level: " + std::to_string(s.levelId) +
                " | Macro: " + (s.macroLoaded ? s.loadedFile : "None") +
                " | Play: " + (s.playing ? "ON" : "OFF");
            auto stLbl = CCLabelBMFont::create(info.c_str(), "chatFont.fnt");
            stLbl->setScale(0.58f);
            stLbl->setPosition({size.width / 2.f, size.height - 46.f});
            m_mainLayer->addChild(stLbl);

            auto menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            m_mainLayer->addChild(menu);

            auto listSpr = ButtonSprite::create("Saved Macros", "goldFont.fnt", "GJ_button_01.png", 0.75f);
            auto listBtn = CCMenuItemSpriteExtra::create(listSpr, this, menu_selector(ModMenuPopup::onOpenSaved));
            listBtn->setPosition({size.width / 2.f, size.height / 2.f + 8.f});
            menu->addChild(listBtn);

            auto playSpr = ButtonSprite::create(
                s.playing ? "Playback: ON" : "Playback: OFF",
                "bigFont.fnt", "GJ_button_02.png", 0.65f
            );
            auto playBtn = CCMenuItemSpriteExtra::create(playSpr, this, menu_selector(ModMenuPopup::onTogglePlay));
            playBtn->setPosition({size.width / 2.f, size.height / 2.f - 36.f});
            menu->addChild(playBtn);

            return true;
        }

        void onOpenSaved(CCObject*) {
            this->onClose(nullptr);
            if (auto p = SavedMacrosPopup::create()) p->show();
        }

        void onTogglePlay(CCObject*) {
            auto& s = automacro::state();
            s.playing = !s.playing;
            this->onClose(nullptr);
            if (auto p = ModMenuPopup::create()) p->show();
        }
    };

    class FloatingLogoButton : public CCLayer {
    public:
        static FloatingLogoButton* create() {
            auto ret = new FloatingLogoButton();
            if (ret && ret->init()) {
                ret->autorelease();
                return ret;
            }
            CC_SAFE_DELETE(ret);
            return nullptr;
        }

        bool init() override {
            if (!CCLayer::init()) return false;
            this->setTouchEnabled(true);
            this->setTouchMode(kCCTouchesOneByOne);
            this->setTouchPriority(-500);
            this->setContentSize({44.f, 44.f});
            this->setAnchorPoint({0.5f, 0.5f});
            this->setID(BTN_TAG_ID);

            CCSprite* spr = CCSprite::create("logo.png"_spr);
            if (!spr) spr = CCSprite::create("logo.png");
            if (spr) {
                auto texSize = spr->getContentSize();
                if (texSize.width > 0.f && texSize.height > 0.f) {
                    spr->setScale(std::min(40.f / texSize.width, 40.f / texSize.height));
                }
                spr->setPosition({22.f, 22.f});
                this->addChild(spr);
            } else {
                auto circle = CCDrawNode::create();
                ccColor4F fill = {0.08f, 0.24f, 0.65f, 0.85f};
                ccColor4F ring = {0.35f, 0.65f, 1.0f, 1.0f};
                circle->drawCircle({22.f, 22.f}, 20.f, fill, 2.5f, ring, 32);
                this->addChild(circle);

                auto playTri = CCLabelBMFont::create(">", "bigFont.fnt");
                playTri->setScale(0.7f);
                playTri->setPosition({23.f, 22.f});
                this->addChild(playTri);
            }

            auto win = CCDirector::get()->getWinSize();
            float savedX = Mod::get()->getSavedValue<float>(POS_X_KEY, win.width * 0.78f);
            float savedY = Mod::get()->getSavedValue<float>(POS_Y_KEY, win.height * 0.72f);
            this->setPosition({savedX, savedY});
            return true;
        }

        bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
            if (!this->isVisible() || !automacro::settingBool("floating-button", true)) return false;
            auto local = this->convertToNodeSpace(touch->getLocation());
            auto sz = this->getContentSize();
            if (local.x < 0.f || local.y < 0.f || local.x > sz.width || local.y > sz.height) {
                return false;
            }
            m_dragging = false;
            m_startTouch = touch->getLocation();
            m_startPos = this->getPosition();
            return true;
        }

        void ccTouchMoved(CCTouch* touch, CCEvent*) override {
            auto cur = touch->getLocation();
            if (ccpDistance(cur, m_startTouch) > 8.f) m_dragging = true;
            if (!m_dragging) return;

            auto delta = ccpSub(cur, m_startTouch);
            auto win = CCDirector::get()->getWinSize();
            float nx = std::clamp(m_startPos.x + delta.x, 24.f, win.width - 24.f);
            float ny = std::clamp(m_startPos.y + delta.y, 24.f, win.height - 24.f);
            this->setPosition({nx, ny});
        }

        void ccTouchEnded(CCTouch*, CCEvent*) override {
            if (m_dragging) {
                auto pos = this->getPosition();
                Mod::get()->setSavedValue<float>(POS_X_KEY, pos.x);
                Mod::get()->setSavedValue<float>(POS_Y_KEY, pos.y);
            } else if (auto p = ModMenuPopup::create()) {
                p->show();
            }
            m_dragging = false;
        }

        void ccTouchCancelled(CCTouch*, CCEvent*) override {
            m_dragging = false;
        }

    private:
        bool m_dragging = false;
        CCPoint m_startTouch{};
        CCPoint m_startPos{};
    };

    inline void syncFloatingButton(bool visible) {
        bool showSetting = automacro::settingBool("floating-button", true);
        auto scene = CCDirector::get()->getRunningScene();
        if (!scene) return;

        auto node = typeinfo_cast<FloatingLogoButton*>(scene->getChildByID(BTN_TAG_ID));
        if (!showSetting) {
            if (node) node->setVisible(false);
            return;
        }
        if (!node) {
            node = FloatingLogoButton::create();
            if (!node) return;
            node->setZOrder(9999);
            scene->addChild(node);
        }
        node->setVisible(visible);
    }
}

class $modify(AMMenu, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        static bool initOnce = false;
        if (!initOnce) {
            initOnce = true;
            // Create dedicated macros folder right away so it shows in Files app
            (void)automacro::dedicatedMacroDir();
            automacro::logErrorFile("AMECmods initialized with logo.png and macros/", true);
        }
        syncFloatingButton(true);
        return true;
    }
};

class $modify(AMPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;
        automacro::state().gameplayActive = false;
        automacro::runAutoPipeline(level);
        syncFloatingButton(true);
        return true;
    }

    void startGame() {
        PlayLayer::startGame();
        automacro::state().gameplayActive = true;
        syncFloatingButton(false);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        automacro::onReset(this);
        if (automacro::state().gameplayActive) {
            syncFloatingButton(false);
        }
    }

    void onQuit() {
        automacro::onQuit();
        PlayLayer::onQuit();
        syncFloatingButton(true);
    }
};

class $modify(AMPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        syncFloatingButton(true);
    }
};

class $modify(AMEndLevelLayer, EndLevelLayer) {
    void customSetup() {
        EndLevelLayer::customSetup();
        syncFloatingButton(true);
    }
};

class $modify(AMBaseLayer, GJBaseGameLayer) {
    void processCommands(float dt) {
        auto& s = automacro::state();
        auto pl = PlayLayer::get();
        bool active = pl && static_cast<GJBaseGameLayer*>(pl) == this;
        if (active && s.playing && s.macroLoaded) {
            int frame = s.currentFrame++;
            while (s.cursor < s.inputs.size() && s.inputs[s.cursor].frame <= frame) {
                auto const& in = s.inputs[s.cursor++];
                s.held[in.player2 ? 1 : 0][in.button] = in.down;
                this->handleButton(in.down, in.button, !in.player2);
            }
        }
        GJBaseGameLayer::processCommands(dt);
    }
};
