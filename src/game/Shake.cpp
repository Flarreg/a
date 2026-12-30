#include "Shake.hpp"
#include "Lab.hpp"
#include "core/ShakeSeed.hpp"

#include <limits>

using namespace geode::prelude;

namespace lab {
namespace {

std::optional<std::uint32_t> forced;
shake::Clock clock;

}

std::optional<std::uint32_t> Shake::seed() { return forced; }

void Shake::attempt(PlayLayer* layer) {
    clock.reset();
    forced.reset();
    // Tests never go by the setting: what a run says about shakes counts, and nothing means the game as it is.
    if (auto& lab = Lab::get(); lab.testing()) {
        if (lab.layer() != layer) return;
        auto const& wish = lab.attempt.run().shake;
        // Set again for every run: resetLevel leaves it as the run before had it. 0172 is the option Disable Shake (updateGameSettings 0x504490).
        layer->m_skipCameraShake = wish ? wish->is == Shakes::Off : GameManager::get()->getGameVariable("0172");
        if (wish && wish->is == Shakes::Seed) forced = wish->seed;
    }
    else if (Mod::get()->getSettingValue<bool>("force-shake-seed")) forced = static_cast<std::uint32_t>(Mod::get()->getSettingValue<std::int64_t>("shake-seed"));
}

void Shake::label(PlayLayer* layer) {
    constexpr auto id = "shake-seed"_spr;
    auto* old = static_cast<Label*>(layer->getChildByID(id));
    bool const shown = forced && !Lab::get().testing();
    if (!shown) { if (old) old->removeFromParent(); return; }
    auto const text = fmt::format("Forced shake seed {}", *forced);
    if (old) return old->setString(text.c_str());
    auto* label = Label::create(text, "bigFont.fnt");
    label->setID(id);
    label->setScale(.25f);
    label->setOpacity(150);
    label->setAnchorPoint({ 0, 0 });
    label->setPosition(4, 4);
    label->setZOrder(1000);
    layer->addChild(label);
}

Shake::Hold::Hold(GJBaseGameLayer* layer, float sixtieths) {
    auto& s = layer->m_gameState;
    if (!forced || !s.m_cameraShakeEnabled || layer != PlayLayer::get()) return;
    if (s.m_lastShakeTime == 0) clock.started();             // shakeCamera has just set it to 0
    if (int const count = clock.due(sixtieths, s.m_cameraShakeInterval); count >= 0) {
        auto const way = shake::thrown(*forced, count);
        s.m_cameraShakeOffset.x = s.m_cameraShakeStrength * way.x;
        s.m_cameraShakeOffset.y = s.m_cameraShakeStrength * way.y;
    }
    // updateCamera 0x345c60 throws if the last throw is below 0, the interval is not above 0, or it has gone by.
    s.m_lastShakeTime = 1;
    m_state = &s;
    m_interval = std::exchange(s.m_cameraShakeInterval, std::numeric_limits<float>::max());
}

Shake::Hold::~Hold() {
    if (m_state) m_state->m_cameraShakeInterval = m_interval;
}

}
