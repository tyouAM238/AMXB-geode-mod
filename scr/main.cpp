#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include "Macro.hpp"

using namespace geode::prelude;

class $modify(AMMenu, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        static bool initStoreOnce = false;
        if (!initStoreOnce) {
            initStoreOnce = true;
            // Ensure mod save folder and macro store folder exist without any popup
            (void)automacro::modMacroStoreDir();
            automacro::logErrorFile("AMECmods initialized (silent mode)", true);
        }
        return true;
    }
};

class $modify(AMPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        if (!automacro::settingBool("pause-menu-button", true)) return;

        auto menu = this->getChildByID("right-button-menu");
        if (!menu) return;

        auto spr = CCSprite::createWithSpriteFrameName("GJ_folderBtn_001.png");
        if (!spr) spr = CCSprite::createWithSpriteFrameName("GJ_plusBtn_001.png");
        if (!spr) return;
        spr->setScale(0.75f);

        auto btn = CCMenuItemSpriteExtra::create(
            spr,
            this,
            menu_selector(AMPauseLayer::onMacroInfo)
        );
        btn->setID("amecmods-pause-btn"_spr);
        menu->addChild(btn);
        menu->updateLayout();
    }

    void onMacroInfo(CCObject*) {
        auto const& s = automacro::state();
        std::string info = "Level ID: " + std::to_string(s.levelId) +
            "\nFound: " + (s.macroFound ? "Yes" : "No") +
            "\nLoaded: " + (s.macroLoaded ? s.loadedFile : "None") +
            "\nPlayback: " + (s.playing ? "ON" : "OFF") +
            "\nMacro folder:\n" + automacro::modMacroStoreDir().string();
        FLAlertLayer::create("AMECmods", info, "OK")->show();
    }
};

class $modify(AMPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;
        automacro::runAutoPipeline(level);
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        automacro::onReset(this);
    }

    void onQuit() {
        automacro::onQuit();
        PlayLayer::onQuit();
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
