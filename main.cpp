#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <chrono>
#include <cmath>

using namespace geode::prelude;

namespace ac {

using Clock = std::chrono::steady_clock;
using TP = Clock::time_point;

constexpr double CPS = 8.8;
constexpr double DELAY = 0.150;          // seconds held before spam starts
constexpr double CPS_FIX = 2.0;          // calibration: raise/lower to hit target CPS
constexpr double HALF = 0.5 / (CPS * CPS_FIX);

struct State {
    bool enabled = true;
    bool physical = false;   // finger is down
    bool spamming = false;   // delay finished
    bool down = false;       // what the game thinks
    bool injecting = false;
    TP pressedAt{};
    TP nextToggle{};
};

State& getState() {
    static State s;
    return s;
}

double secs(TP a, TP b) {
    return std::chrono::duration<double>(b - a).count();
}

TP after(TP t, double s) {
    return t + std::chrono::duration_cast<Clock::duration>(
        std::chrono::duration<double>(s)
    );
}

void inject(GJBaseGameLayer* layer, bool pressed) {
    auto& s = getState();
    s.injecting = true;
    layer->handleButton(pressed, 1, true);
    s.injecting = false;
    s.down = pressed;
}

void reset() {
    auto& s = getState();
    s.physical = s.spamming = s.down = s.injecting = false;
}

// Cube = not in any other gamemode.
bool isCube(PlayerObject* p) {
    return !(p->m_isShip || p->m_isBall || p->m_isBird ||
             p->m_isDart || p->m_isRobot || p->m_isSpider ||
             p->m_isSwing);
}

// Called once per frame. Uses wall-clock time, not dt.
void tick(GJBaseGameLayer* layer) {
    auto& s = getState();
    if (!s.enabled || !s.physical) return;

    auto* player = layer->m_player1;
    if (!player) return;

    auto now = Clock::now();

    if (!isCube(player)) {
        // Left cube mode: restore a real hold.
        if (s.spamming && !s.down) inject(layer, true);
        s.spamming = false;
        s.pressedAt = now;   // delay restarts if we re-enter cube mode
        return;
    }

    // Dash orb in use: keep the real hold and pause spam until the dash ends.
    if (player->m_isDashing) {
        if (s.spamming && !s.down) inject(layer, true);
        s.spamming = false;
        s.pressedAt = now;   // delay restarts after the dash
        return;
    }

    if (!s.spamming) {
        if (secs(s.pressedAt, now) < DELAY) return;
        s.spamming = true;
        inject(layer, false);
        s.nextToggle = after(now, HALF);
        return;
    }

    // At most one toggle per frame, scheduled from the previous toggle
    // so frame quantization doesn't slow the average rate.
    if (now >= s.nextToggle) {
        inject(layer, !s.down);
        s.nextToggle = after(s.nextToggle, HALF);
        // Fell far behind (lag spike): resync instead of bursting.
        if (s.nextToggle < now) s.nextToggle = after(now, HALF);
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
            ac::getState().enabled ? "CAC: ON" : "CAC: OFF",
            "bigFont.fnt"
        );
        if (!m_label) return false;
        m_label->setScale(0.45f);

        auto item = CCMenuItemSpriteExtra::create(
            m_label, this, menu_selector(ACHud::onToggle)
        );

        auto menu = CCMenu::create(item, nullptr);
        menu->setPosition({0, 0});
        // Same position as the UFO button.
        item->setPosition({winSize.width - 55.f, winSize.height - 22.f});
        this->addChild(menu);
        return true;
    }

    void onToggle(CCObject*) {
        auto& s = ac::getState();
        s.enabled = !s.enabled;

        if (!s.enabled) {
            if (auto pl = PlayLayer::get()) {
                if (s.spamming && !s.down && s.physical) {
                    ac::inject(pl, true);
                }
            }
            s.spamming = false;
        }

        if (m_label) m_label->setString(s.enabled ? "CAC: ON" : "CAC: OFF");
    }
};

class $modify(ACGameLayer, GJBaseGameLayer) {
    // Track physical input; everything passes through to the game.
    void handleButton(bool down, int button, bool isPlayer1) {
        auto& s = ac::getState();

        if (!s.injecting && button == 1 && isPlayer1 &&
            static_cast<GJBaseGameLayer*>(PlayLayer::get()) == this) {

            s.physical = down;
            s.spamming = false;
            s.down = down;
            s.pressedAt = ac::Clock::now();
        }

        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void update(float dt) {
        if (static_cast<GJBaseGameLayer*>(PlayLayer::get()) == this) {
            ac::tick(this);
        }
        GJBaseGameLayer::update(dt);
    }
};

class $modify(ACPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        ac::reset();
        if (auto hud = ACHud::create()) this->addChild(hud, 1000);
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