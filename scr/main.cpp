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

    void levelComplete() {
        automacro::onComplete(this);
        PlayLayer::levelComplete();
    }

    void onQuit() {
        automacro::onQuit();
        PlayLayer::onQuit();
    }
};

class $modify(AMBaseLayer, GJBaseGameLayer) {
    bool isActivePlayLayer() {
        auto pl = PlayLayer::get();
        return pl && static_cast<GJBaseGameLayer*>(pl) == this;
    }

    void processCommands(float dt) {
        auto& s = automacro::state();
        if (s.mode == automacro::Mode::Playing && this->isActivePlayLayer()) {
            int frame = m_gameState.m_currentProgress;
            while (s.cursor < s.inputs.size() && s.inputs[s.cursor].frame <= frame) {
                auto const& in = s.inputs[s.cursor++];
                s.held[in.player2 ? 1 : 0][in.button] = in.down;
                s.injecting = true;
                GJBaseGameLayer::handleButton(in.down, in.button, !in.player2);
                s.injecting = false;
            }
        }
        GJBaseGameLayer::processCommands(dt);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        auto& s = automacro::state();
        if (s.mode == automacro::Mode::Recording && !s.injecting &&
            button >= 0 && button <= 3 && this->isActivePlayLayer()) {
            s.inputs.push_back({m_gameState.m_currentProgress, button, down, !isPlayer1});
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};
