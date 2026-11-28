// Touch Auto Clicker  (Android + PC)
//
//  * UN solo boton flotante dentro del nivel: "AC OFF" / "AC ON".
//      - tocar   = activar / apagar
//      - arrastrar = mover el boton (se recuerda la posicion)
//  * Con el autoclicker en ON el mod pulsa y suelta el salto solo, a los CPS elegidos.
//    Los toques manuales se ignoran mientras esta en ON (en modo "solo mientras mantengo"
//    se usan como disparador).
//  * Siempre arranca en OFF al entrar a un nivel.
//  * Ajustes (CPS, tiempo de pulsacion, modo, opacidad): pagina de ajustes del mod en Geode.
//
// Los clics se mandan con GJBaseGameLayer::handleButton desde PlayerObject::update, o sea
// sincronizados con los ticks de fisica del juego (igual que hace un bot de clics).

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>

#include <algorithm>
#include <cstdint>

using namespace geode::prelude;

// ---------------------------------------------------------------------------
//  Estado y ajustes
// ---------------------------------------------------------------------------
namespace ac {

    struct State {
        bool enabled = false;     // autoclicker activado
        bool down = false;        // clic que el mod mantiene pulsado en el juego
        bool holding = false;     // modo "solo mientras mantengo": hay un dedo en pantalla
        bool injecting = false;   // true mientras el mod manda un clic al juego
        double phase = 1e6;       // segundos desde el inicio del ciclo de clic actual
    };

    State& S() {
        static State s;
        return s;
    }

    int cfgCps() {
        return static_cast<int>(std::clamp<std::int64_t>(Mod::get()->getSettingValue<std::int64_t>("cps"), 1, 60));
    }
    int cfgDuty() {
        return static_cast<int>(std::clamp<std::int64_t>(Mod::get()->getSettingValue<std::int64_t>("duty"), 5, 95));
    }
    bool cfgHold() {
        return Mod::get()->getSettingValue<bool>("hold-mode");
    }
    int cfgOpacity() {
        return static_cast<int>(std::clamp<std::int64_t>(Mod::get()->getSettingValue<std::int64_t>("button-opacity"), 10, 100));
    }

    void onStateChanged();   // actualiza el boton (definido mas abajo)

}

// ---------------------------------------------------------------------------
//  Utilidades (toleran diferencias entre versiones de los bindings)
// ---------------------------------------------------------------------------
namespace acx {
namespace {

    template <class T>
    bool isDead(T* p) {
        if constexpr (requires { p->m_isDead; }) {
            return static_cast<bool>(p->m_isDead);
        } else {
            return false;
        }
    }

    template <class L>
    float timeWarp(L* l) {
        if constexpr (requires { l->m_gameState.m_timeWarp; }) {
            return static_cast<float>(l->m_gameState.m_timeWarp);
        } else {
            return 1.f;
        }
    }

}
}

// ---------------------------------------------------------------------------
//  Logica del autoclicker
// ---------------------------------------------------------------------------
namespace ac {

    // Manda un clic "real" al juego (saltandose el filtro de toques manuales).
    void inject(GJBaseGameLayer* pl, bool down) {
        auto& st = S();
        st.injecting = true;
        pl->handleButton(down, 1, true);
        st.injecting = false;
        st.down = down;
    }

    void resetAll() {
        auto& st = S();
        st.enabled = false;
        st.down = false;
        st.holding = false;
        st.injecting = false;
        st.phase = 1e6;
    }

    void setEnabled(bool on) {
        auto& st = S();
        st.enabled = on;
        st.holding = false;
        st.phase = 1e6;   // el primer clic sale al instante
        if (auto* pl = PlayLayer::get()) {
            if (on || st.down) inject(pl, false);   // deja el juego en estado "soltado"
        }
        st.down = false;
        onStateChanged();
    }

    void toggle() {
        setEnabled(!S().enabled);
    }

    // Se llama en cada tick de fisica del jugador 1 mientras esta activado.
    void tick(GJBaseGameLayer* pl, PlayerObject* p, float dt) {
        auto& st = S();

        if (acx::isDead(p)) {
            st.down = false;
            st.phase = 1e6;
            return;
        }

        // modo "solo mientras mantengo": sin dedo en pantalla no se hace nada
        if (cfgHold() && !st.holding) {
            if (st.down) inject(pl, false);
            st.phase = 1e6;
            return;
        }

        // duracion de un tick en segundos (dt viene en "frames de 60 fps" o en segundos)
        const float tw = acx::timeWarp(pl);
        float n = tw > 0.f ? dt / tw : dt;
        if (n > 0.05f) n /= 60.f;
        st.phase += static_cast<double>(n);

        const double period = 1.0 / static_cast<double>(cfgCps());
        const double hold = period * static_cast<double>(cfgDuty()) / 100.0;

        if (!st.down) {
            if (st.phase >= period) {
                st.phase -= period;
                if (st.phase > period) st.phase = 0.0;   // (tras estar parado)
                inject(pl, true);
            }
        } else if (st.phase >= hold) {
            inject(pl, false);
        }
    }

}

// ---------------------------------------------------------------------------
//  Boton flotante ON/OFF
// ---------------------------------------------------------------------------
namespace {

    class AcHud : public CCLayer {
    public:
        static AcHud* s_inst;

        static constexpr float kW = 74.f;
        static constexpr float kH = 32.f;

        static AcHud* create() {
            auto ret = new AcHud();
            if (ret && ret->setup()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        ~AcHud() override {
            if (s_inst == this) s_inst = nullptr;
        }

        bool setup() {
            if (!CCLayer::init()) return false;

            this->setContentSize({kW, kH});

            m_bg = CCLayerColor::create(ccc4(255, 255, 255, 255), kW, kH);
            this->addChild(m_bg);

            m_label = CCLabelBMFont::create("AC OFF", "bigFont.fnt");
            m_label->setPosition({kW / 2.f, kH / 2.f});
            this->addChild(m_label);

            auto win = CCDirector::sharedDirector()->getWinSize();
            const float x = Mod::get()->getSavedValue<float>("hud-x", 12.f);
            const float y = Mod::get()->getSavedValue<float>("hud-y", win.height - kH - 12.f);
            this->setPosition(clampPos({x, y}));

            this->setTouchEnabled(true);

            s_inst = this;
            refresh();
            return true;
        }

        CCPoint clampPos(CCPoint p) const {
            auto win = CCDirector::sharedDirector()->getWinSize();
            p.x = std::clamp(p.x, 0.f, win.width - kW);
            p.y = std::clamp(p.y, 0.f, win.height - kH);
            return p;
        }

        // texto / color / opacidad segun ON-OFF
        void refresh() {
            const bool on = ac::S().enabled;
            const int a = ac::cfgOpacity() * 255 / 100;

            m_bg->setColor(on ? ccColor3B{30, 150, 60} : ccColor3B{0, 0, 0});
            m_bg->setOpacity(static_cast<unsigned char>(on ? a : a * 3 / 4));
            m_label->setOpacity(static_cast<unsigned char>(a));
            m_label->setString(on ? "AC ON" : "AC OFF");

            // que el texto siempre quepa dentro del boton
            const float cw = m_label->getContentSize().width;
            float scale = 0.45f;
            if (cw > 0.f && cw * scale > kW - 10.f) scale = (kW - 10.f) / cw;
            m_label->setScale(scale);
        }

        // ----- tactil: tocar = ON/OFF, arrastrar = mover -----
        void registerWithTouchDispatcher() override {
            CCDirector::sharedDirector()->getTouchDispatcher()->addTargetedDelegate(this, -128, true);
        }

        bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
            if (!this->isVisible()) return false;
            const CCPoint local = this->convertToNodeSpace(touch->getLocation());
            if (local.x < 0.f || local.y < 0.f || local.x > kW || local.y > kH) return false;
            m_dragging = false;
            m_start = touch->getLocation();
            const CCPoint pos = this->getPosition();
            m_offset = CCPoint(pos.x - m_start.x, pos.y - m_start.y);
            return true;
        }

        void ccTouchMoved(CCTouch* touch, CCEvent*) override {
            const CCPoint loc = touch->getLocation();
            const float dx = loc.x - m_start.x;
            const float dy = loc.y - m_start.y;
            if (!m_dragging && (dx * dx + dy * dy) > 100.f) m_dragging = true;   // > 10 px
            if (m_dragging) {
                this->setPosition(clampPos({loc.x + m_offset.x, loc.y + m_offset.y}));
            }
        }

        void ccTouchEnded(CCTouch*, CCEvent*) override {
            if (m_dragging) {
                const CCPoint pos = this->getPosition();
                Mod::get()->setSavedValue<float>("hud-x", pos.x);
                Mod::get()->setSavedValue<float>("hud-y", pos.y);
            } else {
                ac::toggle();
            }
            m_dragging = false;
        }

        void ccTouchCancelled(CCTouch*, CCEvent*) override {
            m_dragging = false;
        }

    private:
        CCLayerColor* m_bg = nullptr;
        CCLabelBMFont* m_label = nullptr;
        CCPoint m_start = {0.f, 0.f};
        CCPoint m_offset = {0.f, 0.f};
        bool m_dragging = false;
    };

    AcHud* AcHud::s_inst = nullptr;

}

namespace ac {

    void onStateChanged() {
        if (AcHud::s_inst) AcHud::s_inst->refresh();
    }

    void attachHud(CCNode* parent) {
        if (!parent) return;
        auto hud = AcHud::create();
        if (hud) parent->addChild(hud, 5000);
    }

}

// ---------------------------------------------------------------------------
//  Hooks
// ---------------------------------------------------------------------------

// Toques manuales: con el autoclicker en ON no llegan al juego.
class $modify(ACGameLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        auto& st = ac::S();

        if (!st.enabled || st.injecting || button != 1 || !isPlayer1) {
            return GJBaseGameLayer::handleButton(down, button, isPlayer1);
        }

        auto* pl = PlayLayer::get();
        if (!pl || static_cast<GJBaseGameLayer*>(pl) != static_cast<GJBaseGameLayer*>(this)) {
            return GJBaseGameLayer::handleButton(down, button, isPlayer1);
        }

        // modo "solo mientras mantengo": el toque del jugador actua de disparador
        if (ac::cfgHold()) {
            st.holding = down;
            if (!down && st.down) ac::inject(pl, false);   // al soltar el dedo, se suelta el clic
        }
        // (en modo automatico el toque simplemente se ignora)
    }
};

// Un clic por "ciclo" dentro de los ticks de fisica del jugador 1.
class $modify(ACPlayer, PlayerObject) {
    void update(float dt) {
        auto& st = ac::S();
        if (st.enabled) {
            auto* pl = PlayLayer::get();
            PlayerObject* self = this;
            if (pl && self == pl->m_player1) {
                ac::tick(pl, self, dt);
            }
        }
        PlayerObject::update(dt);
    }
};

class $modify(ACPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;
        ac::resetAll();          // siempre empieza apagado
        ac::attachHud(this);
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        auto& st = ac::S();
        if (st.enabled && st.down) ac::inject(this, false);
        st.down = false;
        st.phase = 1e6;
    }
};
