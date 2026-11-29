
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>

using namespace geode::prelude;

namespace ac {

constexpr double CPS = 10.0;
constexpr double PERIOD = 1.0 / CPS;
constexpr double PRESS_TIME = PERIOD * 0.5;
constexpr double START_DELAY = 0.15;

struct State {
    bool enabled = true;
    bool holding = false;
    bool down = false;
    bool injecting = false;
    bool autoStarted = false;

    double phase = 0.0;
    double holdTime = 0.0;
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

    if (state.down) {
        inject(layer, false);
    }

    state.holding = false;
    state.autoStarted = false;
    state.phase = 0.0;
    state.holdTime = 0.0;
}

void update(GJBaseGameLayer* layer, PlayerObject* player, float dt) {
    auto& state = getState();

    if (!state.enabled || !state.holding) {
        return;
    }

    // Stop if the player leaves Ball mode.
    if (!player || !player->m_isBall) {
        stop(layer);
        return;
    }

    // Wait before starting automatic clicks.
    if (!state.autoStarted) {
        state.holdTime += dt;

        if (state.holdTime < START_DELAY) {
            return;
        }

        // Release the initial physical press.
        if (state.down) {
            inject(layer, false);
        }

        state.autoStarted = true;
        state.phase = PERIOD;
    }

    state.phase += static_cast<double>(dt);

    // Start the next automatic jump.
    if (!state.down && state.phase >= PERIOD) {
        state.phase -= PERIOD;

        if (state.phase > PERIOD) {
            state.phase = 0.0;
        }

        inject(layer, true);
    }
    // Release the automatic jump.
    else if (state.down && state.phase >= PRESS_TIME) {
        inject(layer, false);
    }
}

}

// Floating ON/OFF button.
class ACHud : public CCLayer {
protected:
    CCLabelBMFont* m_label = nullptr;

public:
    static ACHud* create() {
        auto ret = new ACHud();

        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }

        CC_SAFE_DELETE(ret);
        return nullptr;
    }

    bool init() {
        if (!CCLayer::init()) {
            return false;
        }

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        m_label = CCLabelBMFont::create(
            "AC: ON",
            "bigFont.fnt"
        );

        if (!m_label) {
            return false;
        }

        m_label->setScale(0.45f);

        auto item = CCMenuItemSpriteExtra::create(
            m_label,
            this,
            menu_selector(ACHud::onToggle)
        );

        auto menu = CCMenu::create(item, nullptr);
        menu->setPosition({0, 0});

        item->setPosition({
            winSize.width - 48.f,
            winSize.height - 45.f
        });

        this->addChild(menu);
        updateLabel();

        return true;
    }

    void updateLabel() {
        if (!m_label) {
            return;
        }

        m_label->setString(
            ac::getState().enabled ? "AC: ON" : "AC: OFF"
        );
    }

    void onToggle(CCObject*) {
        auto& state = ac::getState();

        state.enabled = !state.enabled;

        if (!state.enabled) {
            auto* layer = PlayLayer::get();

            if (layer) {
                ac::stop(layer);
            }
        }

        updateLabel();
    }
};

// Detect physical finger presses and releases.
class $modify(ACGameLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        auto& state = ac::getState();

        // Allow generated clicks through.
        if (state.injecting ||
            !state.enabled ||
            button != 1 ||
            !isPlayer1) {

            return GJBaseGameLayer::handleButton(
                down, button, isPlayer1
            );
        }

        auto* playLayer = PlayLayer::get();

        // Only intercept touches in the active level.
        if (!playLayer ||
            static_cast<GJBaseGameLayer*>(playLayer) !=
            static_cast<GJBaseGameLayer*>(this) ||
            !playLayer->m_player1 ||
            !playLayer->m_player1->m_isBall) {

            return GJBaseGameLayer::handleButton(
                down, button, isPlayer1
            );
        }

        if (down) {
            state.holding = true;
            state.autoStarted = false;
            state.holdTime = 0.0;
            state.phase = 0.0;
            state.down = true;

            // Allow the initial normal jump.
            GJBaseGameLayer::handleButton(
                true, button, isPlayer1
            );
        }
        else {
            if (!state.autoStarted) {
                // Short tap: normal jump.
                GJBaseGameLayer::handleButton(
                    false, button, isPlayer1
                );

                state.down = false;
                state.holding = false;
                state.holdTime = 0.0;
                state.phase = 0.0;
            }
            else {
                // Long hold: stop autoclicking.
                ac::stop(playLayer);
            }
        }
    }
};

// Run autoclicking during player updates.
class $modify(ACPlayer, PlayerObject) {
    void update(float dt) {
        auto* playLayer = PlayLayer::get();

        if (playLayer &&
            this == playLayer->m_player1) {

            ac::update(playLayer, this, dt);
        }

        PlayerObject::update(dt);
    }
};

// Initialize for every level.
class $modify(ACPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) {
            return false;
        }

        auto& state = ac::getState();

        state.holding = false;
        state.down = false;
        state.injecting = false;
        state.autoStarted = false;
        state.phase = 0.0;
        state.holdTime = 0.0;

        auto hud = ACHud::create();

        if (hud) {
            this->addChild(hud, 1000);
        }

        return true;
    }
};
