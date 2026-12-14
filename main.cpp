#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <chrono>
#include <deque>
#include <algorithm>

using namespace geode::prelude;

namespace ac {

using Clock = std::chrono::steady_clock;
using TP = Clock::time_point;

// ---- Tuning ----
constexpr int    TRIGGER_TAPS   = 2;      // taps needed...
constexpr double TRIGGER_WINDOW = 0.500;  // ...within this many seconds to switch assist on
constexpr double HOLD_EXIT      = 0.200;  // a press held longer than this is a hold: assist off
constexpr double IDLE_EXIT      = 0.300;  // no new tap for this long: assist off
constexpr double DUTY           = 0.5;    // fraction of each beat spent pressed
constexpr double RATE_FIX       = 4.0;    // calibration like CPS_FIX: raise if assisted clicks feel too slow
constexpr double MIN_PERIOD     = 0.050;  // fastest tempo it will copy (20 CPS)
constexpr double MAX_PERIOD     = 0.250;  // slowest tempo it will copy (4 CPS)
constexpr double SMOOTH         = 0.3;    // how fast it follows tempo changes (0 to 1)

struct State {
    bool enabled = true;
    bool physical = false;   // finger is down
    bool gameDown = false;   // what the game thinks
    bool assist = false;     // assist is active
    bool injecting = false;
    double period = 0.1;     // seconds per beat (copied from your taps)
    TP pressedAt{};          // when the current real press began
    TP lastTap{};            // when the last real press began
    TP cycleStart{};         // when the mod's current press began
    std::deque<TP> taps;     // recent real presses
};

State& getState() {
    static State s;
    return s;
}

double secs(TP a, TP b) {
    return std::chrono::duration<double>(b - a).count();
}

void inject(GJBaseGameLayer* layer, bool pressed) {
    auto& s = getState();
    s.injecting = true;
    layer->handleButton(pressed, 1, true);
    s.injecting = false;
    s.gameDown = pressed;
}

// Make the game match the finger again.
void syncToFinger(GJBaseGameLayer* layer) {
    auto& s = getState();
    if (s.physical && !s.gameDown) inject(layer, true);
    else if (!s.physical && s.gameDown) inject(layer, false);
}

void endAssist(GJBaseGameLayer* layer) {
    auto& s = getState();
    if (!s.assist) return;
    s.assist = false;
    s.taps.clear();
    syncToFinger(layer);
}

void reset() {
    auto& s = getState();
    s.physical = s.gameDown = s.assist = s.injecting = false;
    s.taps.clear();
}

// Real press/release. Returns true if the mod swallows it.
bool onPhysical(GJBaseGameLayer* layer, bool down) {
    auto& s = getState();
    auto now = Clock::now();
    auto* player = layer->m_player1;
    bool active = s.enabled && player && player->m_isShip;

    if (down) {
        double gap = secs(s.lastTap, now);   // time since previous real press
        s.physical = true;
        s.pressedAt = now;
        s.lastTap = now;

        if (!active) {
            s.assist = false;
            s.taps.clear();
            s.gameDown = true;
            return false;
        }

        if (!s.assist) {
            // Record the tap and look for fast tapping.
            s.taps.push_back(now);
            while (!s.taps.empty() && secs(s.taps.front(), now) > TRIGGER_WINDOW) {
                s.taps.pop_front();
            }

            if (static_cast<int>(s.taps.size()) < TRIGGER_TAPS) {
                s.gameDown = true;
                return false;   // normal tap: pass through
            }

            double avg = secs(s.taps.front(), s.taps.back()) / (s.taps.size() - 1);
            s.period = std::clamp(avg, MIN_PERIOD, MAX_PERIOD);
            s.assist = true;
        }
        else if (gap >= MIN_PERIOD * 0.5 && gap <= IDLE_EXIT) {
            // Follow tempo changes smoothly.
            s.period = std::clamp(
                s.period * (1.0 - SMOOTH) + gap * SMOOTH,
                MIN_PERIOD, MAX_PERIOD
            );
        }

        // Assist is on: press now and restart the beat from this tap.
        if (!s.gameDown) inject(layer, true);
        s.cycleStart = now;
        return true;
    }

    // Finger lifted.
    bool wasHold = secs(s.pressedAt, now) > HOLD_EXIT;
    s.physical = false;
    if (wasHold) s.taps.clear();

    if (s.assist && active) return true;   // the mod controls releases

    s.assist = false;
    s.gameDown = false;
    return false;
}

// Called once per frame. Uses wall-clock time, not dt.
void tick(GJBaseGameLayer* layer) {
    auto& s = getState();
    if (!s.assist) return;

    auto* player = layer->m_player1;
    if (!s.enabled || !player || !player->m_isShip) {
        endAssist(layer);
        return;
    }

    auto now = Clock::now();

    // Real hold: hand control back.
    if (s.physical && secs(s.pressedAt, now) > HOLD_EXIT) {
        endAssist(layer);
        return;
    }

    // Stopped tapping: hand control back.
    if (!s.physical && secs(s.lastTap, now) > IDLE_EXIT) {
        endAssist(layer);
        return;
    }

    double beat = s.period / RATE_FIX;

    // At most one toggle per frame.
    if (s.gameDown) {
        if (secs(s.cycleStart, now) >= beat * DUTY) inject(layer, false);
    } else {
        // You missed a beat: keep the rhythm going.
        if (secs(s.cycleStart, now) >= beat) {
            inject(layer, true);
            s.cycleStart = now;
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
            ac::getState().enabled ? "SAC: ON" : "SAC: OFF",
            "bigFont.fnt"
        );
        if (!m_label) return false;
        m_label->setScale(0.45f);

        auto item = CCMenuItemSpriteExtra::create(
            m_label, this, menu_selector(ACHud::onToggle)
        );

        auto menu = CCMenu::create(item, nullptr);
        menu->setPosition({0, 0});
        // One row below the ball AC button.
        item->setPosition({winSize.width - 55.f, winSize.height - 68.f});
        this->addChild(menu);
        return true;
    }

    void onToggle(CCObject*) {
        auto& s = ac::getState();
        s.enabled = !s.enabled;

        if (!s.enabled) {
            if (auto pl = PlayLayer::get()) ac::endAssist(pl);
            s.taps.clear();
        }

        if (m_label) m_label->setString(s.enabled ? "SAC: ON" : "SAC: OFF");
    }
};

class $modify(ACGameLayer, GJBaseGameLayer) {
    // Real touches come through here; the mod may swallow them.
    void handleButton(bool down, int button, bool isPlayer1) {
        auto& s = ac::getState();

        if (!s.injecting && button == 1 && isPlayer1 &&
            static_cast<GJBaseGameLayer*>(PlayLayer::get()) == this) {

            if (ac::onPhysical(this, down)) return;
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