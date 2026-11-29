
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>

using namespace geode::prelude;

namespace ac {

constexpr double CPS = 10.0;
constexpr double PERIOD = 1.0 / CPS;
constexpr double PRESS_TIME = PERIOD * 0.5;

constexpr double DELAYS[] = {
    0.15,
    0.20,
    0.25,
    0.30,
    0.35
};

constexpr int DELAY_COUNT = 5;

struct State {
    bool enabled = true;
    bool holding = false;
    bool down = false;
    bool injecting = false;
    bool autoStarted = false;

    int delayIndex = 0;

    double phase = 0.0;
    double holdTime = 0.0;
};

State& getState() {
    static State state;
    return state;
}

double getDelay() {
    auto& state = getState();
    return DELAYS[state.delayIndex];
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

void update(
    GJBaseGameLayer* layer,
    PlayerObject* player,
    float dt
) {
    auto& state = getState();

    if (!state.enabled || !state.holding) {
        return;
    }

    // Only activate in Ball mode.
    if (!player || !player->m_isBall) {
        stop(layer);
        return;
    }

    // Wait for the selected delay.
    if (!state.autoStarted) {
        state.holdTime += dt;

        if (state.holdTime < getDelay()) {
            return;
        }

        // Release the original physical press.
        if (state.down) {
            inject(layer, false);
        }

        state.autoStarted = true;
        state.phase = PERIOD;
    }

    state.phase += static_cast<double>(dt);

    // Press jump.
    if (!state.down && state.phase >= PERIOD) {
        state.phase -= PERIOD;

        if (state.phase > PERIOD) {
            state.phase = 0.0;
        }

        inject(layer, true);
    }

    // Release jump.
    else if (state.down && state.phase >= PRESS_TIME) {
        inject(layer, false);
    }
}

}

// Floating control buttons.
class ACHud : public CCLayer {
protected:
    CCLabelBMFont* m_label = nullptr;
    CCLabelBMFont* m_delayLabel = nullptr;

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

        auto winSize =
            CCDirector::sharedDirector()->getWinSize();

        // ON/OFF button label.
        m_label = CCLabelBMFont::create(
            "AC: ON",
            "bigFont.fnt"
        );

        if (!m_label) {
            return false;
        }

        m_label->setScale(0.45f);

        auto acItem = CCMenuItemSpriteExtra::create(
            m_label,
            this,
            menu_selector(ACHud::onToggle)
        );

        // Delay button label.
        m_delayLabel = CCLabelBMFont::create(
            "150 ms",
            "bigFont.fnt"
        );

        if (!m_delayLabel) {
            return false;
        }

        m_delayLabel->setScale(0.45f);

        auto delayItem = CCMenuItemSpriteExtra::create(
            m_delayLabel,
            this,
            menu_selector(ACHud::onDelay)
        );

        // Put both buttons in the top-right corner.
        auto menu = CCMenu::create(
            acItem,
            delayItem,
            nullptr
        );

        menu->setPosition({0, 0});

        acItem->setPosition({
            winSize.width - 48.f,
            winSize.height - 45.f
        });

        delayItem->setPosition({
            winSize.width - 140.f,
            winSize.height - 45.f
        });

        this->addChild(menu);

        updateLabels();

        return true;
    }

    void updateLabels() {
        auto& state = ac::getState();

        if (m_label) {
            m_label->setString(
                state.enabled ? "AC: ON" : "AC: OFF"
            );
        }

        if (m_delayLabel) {
            int milliseconds = static_cast<int>(
                ac::getDelay() * 1000.0
            );

            char text[32];

            snprintf(
                text,
                sizeof(text),
                "%d ms",
                milliseconds
            );

            m_delayLabel->setString(text);
        }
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

        updateLabels();
    }

    void onDelay(CCObject*) {
        auto& state = ac::getState();

        state.delayIndex++;

        if (state.delayIndex >= ac::DELAY_COUNT) {
            state.delayIndex = 0;
        }

        updateLabels();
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

        // Only intercept touches in the active Ball level.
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

            // Register the original normal jump.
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
