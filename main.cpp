
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>

using namespace geode::prelude;

namespace ac {

constexpr double CPS = 10.0;
constexpr double PERIOD = 1.0 / CPS;
constexpr double PRESS_TIME = PERIOD * 0.5;

struct State {
    bool holding = false;
    bool down = false;
    bool injecting = false;
    double phase = 0.0;
};

State& getState() {
    static State state;
    return state;
}

void inject(GJBaseGameLayer* layer, bool pressed) {
    auto& state = getState();

    state.injecting = true;
    layer->handleButton(pressed, 1, true);
    state.injecting = false;

    state.down = pressed;
}

void stop(GJBaseGameLayer* layer) {
    auto& state = getState();

    state.holding = false;
    state.phase = 0.0;

    if (state.down) {
        inject(layer, false);
    }
}

void update(GJBaseGameLayer* layer, float dt) {
    auto& state = getState();

    if (!state.holding) {
        return;
    }

    state.phase += static_cast<double>(dt);

    if (!state.down && state.phase >= PERIOD) {
        state.phase -= PERIOD;

        if (state.phase > PERIOD) {
            state.phase = 0.0;
        }

        inject(layer, true);
    }
    else if (state.down && state.phase >= PRESS_TIME) {
        inject(layer, false);
    }
}

}

// Detect physical finger presses and releases.
class $modify(ACGameLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        auto& state = ac::getState();

        // Allow automatically generated clicks through.
        if (state.injecting) {
            GJBaseGameLayer::handleButton(
                down, button, isPlayer1
            );
            return;
        }

        // Only intercept the normal jump button.
        if (button != 1 || !isPlayer1) {
            GJBaseGameLayer::handleButton(
                down, button, isPlayer1
            );
            return;
        }

        auto* playLayer = PlayLayer::get();

        // Only work during an actual level.
        if (!playLayer ||
            static_cast<GJBaseGameLayer*>(playLayer) !=
            static_cast<GJBaseGameLayer*>(this)) {

            GJBaseGameLayer::handleButton(
                down, button, isPlayer1
            );
            return;
        }

        if (down) {
            // Finger touched the screen.
            state.holding = true;
            state.phase = ac::PERIOD;
        }
        else {
            // Finger lifted: stop immediately.
            ac::stop(playLayer);
        }

        // Do not pass physical touches to the game.
        // Our automatic clicks replace them.
    }
};

// Run the automatic clicking during player updates.
class $modify(ACPlayer, PlayerObject) {
    void update(float dt) {
        auto* playLayer = PlayLayer::get();

        if (playLayer &&
            this == playLayer->m_player1) {

            ac::update(playLayer, dt);
        }

        PlayerObject::update(dt);
    }
};

// Initialize the mod for each level.
class $modify(ACPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) {
            return false;
        }

        auto& state = ac::getState();

        state.holding = false;
        state.down = false;
        state.injecting = false;
        state.phase = 0.0;

        return true;
    }
};
