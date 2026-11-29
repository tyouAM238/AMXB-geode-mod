#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include "Macro.hpp"

using namespace geode::prelude;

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
        if (s.playing && pl && static_cast<GJBaseGameLayer*>(pl) == this) {
            int frame = m_gameState.m_currentProgress;
            while (s.cursor < s.inputs.size() && s.inputs[s.cursor].frame <= frame) {
                auto const& in = s.inputs[s.cursor++];
                s.held[in.player2 ? 1 : 0][in.button] = in.down;
                this->handleButton(in.down, in.button, !in.player2);
            }
        }
        GJBaseGameLayer::processCommands(dt);
    }
};
