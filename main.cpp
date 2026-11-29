
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <cstdio>

using namespace geode::prelude;

namespace ac {

constexpr int CPS_VALUES[] = {
    5, 6, 7, 8, 9, 10, 11
};

constexpr int CPS_COUNT = 7;

constexpr int DELAY_VALUES[] = {
    150, 200, 250, 300, 350, 400,
    450, 500, 550, 600, 650, 700,
    750, 800, 850, 900, 950, 1000
};

constexpr int DELAY_COUNT = 18;

constexpr double PRESS_RATIO = 0.5;

struct State {
    bool enabled = true;
    bool holding = false;
    bool down = false;
    bool injecting = false;
    bool autoStarted = false;

    int cpsIndex = 5;
    int delayIndex = 0;

    double holdTime = 0.0;
    double timeSincePress = 0.0;
    double pressElapsed = 0.0;
};

State& getState() {
    static State state;
    return state;
}

int getCps() {
    return CPS_VALUES[getState().cpsIndex];
}

int getDelayMs() {
    return DELAY_VALUES[getState().delayIndex];
}

double getPeriod() {
    return 1.0 / static_cast<double>(getCps());
}

double getPressTime() {
    return getPeriod() * PRESS_RATIO;
}

double getDelay() {
    return static_cast<double>(getDelayMs()) / 1000.0;
}

void inject(GJBaseGameLayer* layer, bool pressed) {
    auto& state = getState();

    state.injecting = true;
    layer->handleButton(pressed, 1, true);
    state.injecting = false;

    state.down = pressed;
}

void reset(GJBaseGameLayer* layer) {
    auto& state = getState();

    if (state.down && layer) {
        inject(layer, false);
    }

    state.holding = false;
    state.autoStarted = false;
    state.holdTime = 0.0;
    state.timeSincePress = 0.0;
    state.pressElapsed = 0.0;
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

    // Only operate in Ball mode.
    if (!player || !player->m_isBall) {
        reset(layer);
        return;
    }

    const double delta = static_cast<double>(dt);

    // Wait for the selected starting delay.
    if (!state.autoStarted) {
        state.holdTime += delta;

        if (state.holdTime < getDelay()) {
            return;
        }

        state.autoStarted = true;

        // Start the first click immediately after the delay.
        state.timeSincePress = 0.0;
        state.pressElapsed = 0.0;

        inject(layer, true);
        return;
    }

    // Track time since the last automatic press.
    state.timeSincePress += delta;

    // Track how long the current press has been held.
    if (state.down) {
        state.pressElapsed += delta;

        if (state.pressElapsed >= getPressTime()) {
            inject(layer, false);
            state.pressElapsed = 0.0;
        }
    }

    // Start the next click at the selected CPS interval.
    else if (state.timeSincePress >= getPeriod()) {
        state.timeSincePress -= getPeriod();

        inject(layer, true);
        state.pressElapsed = 0.0;
    }
}

}

// Floating control buttons.
class ACHud : public CCLayer {
protected:
    CCLabelBMFont* m_label = nullptr;
    CCLabelBMFont* m_delayLabel = nullptr;
    CCLabelBMFont* m_cpsLabel = nullptr;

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

        m_label = CCLabelBMFont::create(
            "AC: ON",
            "bigFont.fnt"
        );

        if (!m_label) return false;

        m_label->setScale(0.45f);

        auto acItem = CCMenuItemSpriteExtra::create(
            m_label,
            this,
            menu_selector(ACHud::onToggle)
        );

        m_delayLabel = CCLabelBMFont::create(
            "150 ms",
            "bigFont.fnt"
        );

        if (!m_delayLabel) return false;

        m_delayLabel->setScale(0.45f);

        auto delayItem = CCMenuItemSpriteExtra::create(
            m_delayLabel,
            this,
            menu_selector(ACHud::onDelay)
        );

        m_cpsLabel = CCLabelBMFont::create(
            "10 CPS",
            "bigFont.fnt"
        );

        if (!m_cpsLabel) return false;

        m_cpsLabel->setScale(0.45f);

        auto cpsItem = CCMenuItemSpriteExtra::create(
            m_cpsLabel,
            this,
            menu_selector(ACHud::onCps)
        );

        auto menu = CCMenu::create(
            acItem,
            delayItem,
            cpsItem,
            nullptr
        );

        menu->setPosition({0, 0});

        acItem->setPosition({
            winSize.width - 48.f,
            winSize.height - 45.f
        });

        delayItem->setPosition({
            winSize.width - 145.f,
            winSize.height - 45.f
        });

        cpsItem->setPosition({
            winSize.width - 240.f,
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
            char text[32];

            std::snprintf(
                text,
                sizeof(text),
                "%d ms",
                ac::getDelayMs()
            );

            m_delayLabel->setString(text);
        }

        if (m_cpsLabel) {
            char text[32];

            std::snprintf(
                text,
                sizeof(text),
                "%d CPS",
                ac::getCps()
            );

            m_cpsLabel->setString(text);
        }
    }

    void onToggle(CCObject*) {
        auto& state = ac::getState();

        state.enabled = !state.enabled;

        if (!state.enabled) {
            ac::reset(PlayLayer::get());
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

    void onCps(CCObject*) {
        auto& state = ac::getState();

        state.cpsIndex++;

        if (state.cpsIndex >= ac::CPS_COUNT) {
            state.cpsIndex = 0;
        }

        updateLabels();
    }
};

// Intercept physical finger presses and releases.
class $modify(ACGameLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        auto& state = ac::getState();

        if (state.injecting ||
            !state.enabled ||
            button != 1 ||
            !isPlayer1) {

            return GJBaseGameLayer::handleButton(
                down, button, isPlayer1
            );
        }

        auto* playLayer = PlayLayer::get();

        // Only intercept the actual PlayLayer in Ball mode.
        if (!playLayer ||
            static_cast<GJBaseGameLayer*>(playLayer) !=
            static_cast<GJBaseGameLayer*>(this) ||
            !playLayer->m_player1 ||
            !playLayer->m_player1->m_isBall) {

            return GJBaseGameLayer::handleButton(
                down, button, isPlayer1
            );
        }

        // Physical press: start the hold timer.
        if (down) {
            if (!state.holding) {
                state.holding = true;
                state.autoStarted = false;
                state.holdTime = 0.0;
                state.timeSincePress = 0.0;
                state.pressElapsed = 0.0;
            }

            // Do not pass the physical press to the game.
            return;
        }

        // Physical release: stop immediately.
        if (state.holding) {
            ac::reset(playLayer);
        }
    }
};

// Run the scheduler during player updates.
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
        state.holdTime = 0.0;
        state.timeSincePress = 0.0;
        state.pressElapsed = 0.0;

        auto hud = ACHud::create();

        if (hud) {
            this->addChild(hud, 1000);
        }

        return true;
    }
};
