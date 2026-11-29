#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include "Macro.hpp"

using namespace geode::prelude;

class $modify(AMMenu, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        static bool shown = false;
        if (!shown) {
            shown = true;
            automacro::dbg("AMECmods menu loaded", true);
            if (automacro::setting("show-toast")) {
                queueInMainThread([] {
                    Notification::create("AMECmods loaded", NotificationIcon::Success, 2.5f)->show();
                });
            }
        }
        return true;
    }
};

class $modify(AMPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;
        automacro::onLevelEnter(level);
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
        if (active) {
            automacro::flushToast();
            if (s.playing) {
                int frame = m_gameState.m_currentProgress;
                while (s.cursor < s.inputs.size() && s.inputs[s.cursor].frame <= frame) {
                    auto const& in = s.inputs[s.cursor++];
                    static int logged = 0;
                    if (logged < 6) {
                        ++logged;
                        automacro::dbg("inject frame=" + std::to_string(in.frame) +
                                       " down=" + std::to_string(in.down));
                    }
                    s.held[in.player2 ? 1 : 0][in.button] = in.down;
                    this->handleButton(in.down, in.button, !in.player2);
                }
            }
        }
        GJBaseGameLayer::processCommands(dt);
    }
};
