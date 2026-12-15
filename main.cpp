#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <chrono>

using namespace geode::prelude;

namespace ac {

using Clock = std::chrono::steady_clock;
using TP = Clock::time_point;

// ---- Tuning ----
constexpr double FAST_WINDOW = 0.250;  // a click is "fast" if it comes within this of the previous click
constexpr int    EXTRA_START = 3;      // first click of a fast run that gets an extra click
constexpr int    EXTRA_EVERY = 2;      // then every Nth click after that
constexpr double EXTRA_DELAY = 0.020;  // the extra click starts this long after your click starts
constexpr double EXTRA_GAP   = 0.010;  // short release that separates your click from the extra one
constexpr double EXTRA_HOLD  = 0.030;  // the extra click is held at least this long
constexpr double HOLD_MAX    = 0.200;  // a press held longer than this is a hold, not a fast click

static_assert(EXTRA_DELAY > EXTRA_GAP, "EXTRA_DELAY must be longer than EXTRA_GAP");

enum class Phase { Idle, Delay, Gap, Pulse };

struct State {
    bool enabled = true;
    bool physical = false;   // finger is down
    bool gameDown = false;   // what the game thinks
    bool injecting = false;

    int comboCount = 0;      // clicks in the current fast run (this one included)
    TP pressedAt{};          // when the current real press began
    TP lastPress{};          // when the previous real press began

    Phase phase = Phase::Idle;
    TP phaseAt{};            // when the current phase ends
    bool modDown = false;    // the extra click is being held
    bool forceUp = false;    // short forced release before the extra click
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

// What the game should see: your finger or the extra click, minus the forced gap.
bool wanted() {
    auto& s = getState();
    return (s.physical || s.modDown) && !s.forceUp;
}

void inject(GJBaseGameLayer* layer, bool pressed) {
    auto& s = getState();
    s.injecting = true;
    layer->handleButton(pressed, 1, true);
    s.injecting = false;
    s.gameDown = pressed;
}

// Make the game match what it should see.
void syncGame(GJBaseGameLayer* layer) {
    bool want = wanted();
    if (want != getState().gameDown) inject(layer, want);
}

// Drop any extra click in progress and hand the button back to your finger.
void cancelExtra() {
    auto& s = getState();
    s.phase = Phase::Idle;
    s.modDown = false;
    s.forceUp = false;
}

void endExtra(GJBaseGameLayer* layer) {
    cancelExtra();
    syncGame(layer);
}

void reset() {
    auto& s = getState();
    s.physical = s.gameDown = s.injecting = false;
    s.comboCount = 0;
    s.pressedAt = s.lastPress = TP{};
    cancelExtra();
}

// True while you're in a fast run that is getting extra clicks.
bool boosting() {
    auto& s = getState();
    return s.enabled && s.comboCount >= EXTRA_START &&
           secs(s.lastPress, Clock::now()) <= FAST_WINDOW;
}

// Real press/release. Returns true if the mod swallows it.
bool onPhysical(GJBaseGameLayer* layer, bool down) {
    auto& s = getState();
    auto now = Clock::now();
    auto* player = layer->m_player1;
    bool active = s.enabled && player && player->m_isShip;

    s.physical = down;

    if (!active) {
        // Not in ship mode (or mod off): plain pass-through.
        cancelExtra();
        s.comboCount = 0;
    }
    else if (down) {
        s.pressedAt = now;
        cancelExtra();   // a new click ends any extra click still running

        // Count fast clicks in a row.
        if (secs(s.lastPress, now) <= FAST_WINDOW) s.comboCount++;
        else s.comboCount = 1;
        s.lastPress = now;

        // 3rd, 5th, 7th... click of a fast run gets an extra click.
        if (s.comboCount >= EXTRA_START &&
            (s.comboCount - EXTRA_START) % EXTRA_EVERY == 0) {
            s.phase = Phase::Delay;
            s.phaseAt = after(now, EXTRA_DELAY - EXTRA_GAP);
        }
    }
    else if (secs(s.pressedAt, now) > HOLD_MAX) {
        s.comboCount = 0;   // a hold breaks the fast run
    }

    bool want = wanted();
    if (want == s.gameDown) return true;   // game already matches: swallow
    if (want == down) {                    // same as the real event: pass through
        s.gameDown = want;
        return false;
    }
    inject(layer, want);
    return true;
}

// Called once per frame. Uses wall-clock time, not dt.
void tick(GJBaseGameLayer* layer) {
    auto& s = getState();
    if (s.phase == Phase::Idle) return;

    auto* player = layer->m_player1;
    if (!s.enabled || !player || !player->m_isShip) {
        endExtra(layer);
        return;
    }

    auto now = Clock::now();
    if (now < s.phaseAt) return;

    switch (s.phase) {
        case Phase::Delay:   // cut your click short with a brief release
            s.forceUp = true;
            s.phase = Phase::Gap;
            s.phaseAt = after(now, EXTRA_GAP);
            break;
        case Phase::Gap:     // gap over: the extra click
            s.forceUp = false;
            s.modDown = true;
            s.phase = Phase::Pulse;
            s.phaseAt = after(now, EXTRA_HOLD);
            break;
        case Phase::Pulse:   // extra click over
            s.modDown = false;
            s.phase = Phase::Idle;
            break;
        default:
            break;
    }

    syncGame(layer);
}

}

class ACHud : public CCLayer {
protected:
    CCLabelBMFont* m_label = nullptr;
    bool m_lastActive = false;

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

        this->scheduleUpdate();
        return true;
    }

    // Green "ACTIVE" label while extra clicks are being added.
    void update(float) {
        bool on = ac::boosting();
        if (!m_label || on == m_lastActive) return;

        auto& s = ac::getState();
        m_lastActive = on;
        m_label->setString(
            on ? "SAC: ACTIVE" : (s.enabled ? "SAC: ON" : "SAC: OFF")
        );
        m_label->setColor(on ? ccc3(0, 255, 0) : ccc3(255, 255, 255));
    }

    void onToggle(CCObject*) {
        auto& s = ac::getState();
        s.enabled = !s.enabled;

        if (!s.enabled) {
            s.comboCount = 0;
            if (auto pl = PlayLayer::get()) ac::endExtra(pl);
            else ac::cancelExtra();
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