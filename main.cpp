
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>

using namespace geode::prelude;

namespace ac {

constexpr double CPS = 7.0;
constexpr double DELAY = 0.340;
constexpr double PERIOD = 1.0 / CPS;
constexpr double PRESS_TIME = PERIOD / 2.0;

struct State {
    bool enabled = true;
    bool holding = false;
    bool autoStarted = false;
    bool down = false;
    bool injecting = false;

    double elapsed = 0.0;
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

    if (state.down && layer) {
        inject(layer, false);
    }

    state.holding = false;
    state.autoStarted = false;
    state.elapsed = 0.0;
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

    if (!player || !player->m_isBall) {
        stop(layer);
        return;
    }

    state.elapsed += static_cast<double>(dt);

    // Wait 340 ms before starting.
    if (!state.autoStarted) {
        if (state.elapsed < DELAY) {
            return;
        }

        state.autoStarted = true;
        state.elapsed -= DELAY;

        // Start the first click.
        inject(layer, true);
        return;
    }

    // One timer controls both press and release.
    if (state.down) {
        if (state.elapsed >= PRESS_TIME) {
            state.elapsed -= PRESS_TIME;
            inject(layer, false);
        }
    }
    else {
        if (state.elapsed >= PERIOD - PRESS_TIME) {
            state.elapsed -= (PERIOD - PRESS_TIME);
            inject(layer, true);
        }
    }
}

}

// One floating ON/OFF button.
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

        auto winSize =
            CCDirector::sharedDirector()->getWinSize();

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
            winSize.width - 55.f,
            winSize.height - 45.f
        });

        this->addChild(menu);

        return true;
    }

    void onToggle(CCObject*) {
        auto& state = ac::getState();

        state.enabled = !state.enabled;

        if (!state.enabled) {
            ac::stop(PlayLayer::get());
        }

        if (m_label) {
            m_label->setString(
                state.enabled ? "AC: ON" : "AC: OFF"
            );
        }
    }
};

// Intercept physical input.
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
            if (!state.holding) {
                state.holding = true;
                state.autoStarted = false;
                state.elapsed = 0.0;
            }

            // Physical press is intercepted.
            return;
        }

        // Physical release stops everything.
        if (state.holding) {
            ac::stop(playLayer);
        }
    }
};

// Run the click scheduler.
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

// Initialize each level.
class $modify(ACPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) {
            return false;
        }

        auto& state = ac::getState();

        state.holding = false;
        state.autoStarted = false;
        state.down = false;
        state.injecting = false;
        state.elapsed = 0.0;

        auto hud = ACHud::create();

        if (hud) {
            this->addChild(hud, 1000);
        }

        return true;
    }
};
