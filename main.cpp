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
    bool physical = false;   // player is physically holding
    bool spamming = false;   // delay finished, we're controlling input
    bool down = false;       // what the game currently thinks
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

void reset() {
    auto& s = getState();
    s.physical = false;
    s.spamming = false;
    s.down = false;
    s.injecting = false;
    s.elapsed = 0.0;
}

void update(GJBaseGameLayer* layer, PlayerObject* player, float dt) {
    auto& s = getState();

    if (!s.enabled || !s.physical) return;

    if (!player->m_isBall) {
        // Left ball mode mid-hold: hand control back to the real hold.
        if (s.spamming && !s.down) inject(layer, true);
        s.spamming = false;
        s.elapsed = 0.0;
        return;
    }

    s.elapsed += static_cast<double>(dt);

    if (!s.spamming) {
        if (s.elapsed < DELAY) return;
        s.spamming = true;
        s.elapsed = 0.0;
        inject(layer, false); // start the cycle with a release
        return;
    }

    if (s.down) {
        if (s.elapsed >= PRESS_TIME) {
            s.elapsed -= PRESS_TIME;
            inject(layer, false);
        }
    } else {
        if (s.elapsed >= PERIOD - PRESS_TIME) {
            s.elapsed -= (PERIOD - PRESS_TIME);
            inject(layer, true);
        }
    }
}

}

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
        if (!CCLayer::init()) return false;

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        m_label = CCLabelBMFont::create(
            ac::getState().enabled ? "AC: ON" : "AC: OFF",
            "bigFont.fnt"
        );
        if (!m_label) return false;
        m_label->setScale(0.45f);

        auto item = CCMenuItemSpriteExtra::create(
            m_label, this, menu_selector(ACHud::onToggle)
        );

        auto menu = CCMenu::create(item, nullptr);
        menu->setPosition({0, 0});
        item->setPosition({winSize.width - 55.f, winSize.height - 45.f});
        this->addChild(menu);

        return true;
    }

    void onToggle(CCObject*) {
        auto& s = ac::getState();
        s.enabled = !s.enabled;

        if (!s.enabled) {
            if (auto pl = PlayLayer::get()) {
                if (s.spamming && !s.down && s.physical) {
                    ac::inject(pl, true); // keep a real hold going
                }
            }
            s.spamming = false;
            s.elapsed = 0.0;
        }

        if (m_label) {
            m_label->setString(s.enabled ? "AC: ON" : "AC: OFF");
        }
    }
};

// Track physical input. Everything passes through to the game.
class $modify(ACGameLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        auto& s = ac::getState();

        if (!s.injecting && button == 1 && isPlayer1 &&
            static_cast<GJBaseGameLayer*>(PlayLayer::get()) == this) {

            if (down) {
                s.physical = true;
                s.spamming = false;
                s.elapsed = 0.0;
                s.down = true;
            } else {
                s.physical = false;
                s.spamming = false;
                s.elapsed = 0.0;
                s.down = false;
            }
        }

        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

// Run the click scheduler.
class $modify(ACPlayer, PlayerObject) {
    void update(float dt) {
        auto* pl = PlayLayer::get();
        if (pl && this == pl->m_player1) {
            ac::update(pl, this, dt);
        }
        PlayerObject::update(dt);
    }
};

class $modify(ACPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;

        ac::reset();

        if (auto hud = ACHud::create()) {
            this->addChild(hud, 1000);
        }
        return true;
    }

    void resetLevel() {
        ac::reset();
        PlayLayer::resetLevel();
    }

    void onQuit() {
        ac::reset();
        PlayLayer::onQuit();
    }
};