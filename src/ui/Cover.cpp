#include "Cover.hpp"
#include "game/Lab.hpp"

#include <Geode/ui/OverlayManager.hpp>
#include <Geode/ui/ProgressBar.hpp>

using namespace geode::prelude;

namespace lab {
namespace {

class CoverLayer final : public CCLayerColor {
    Label* m_count = nullptr;
    Label* m_test = nullptr;
    ProgressBar* m_bar = nullptr;
    std::string m_shown;

    bool init() override {
        if (!CCLayerColor::initWithColor({ 18, 18, 20, 255 })) return false;
        this->setID("cover"_spr);
        auto const size = CCDirector::get()->getWinSize();
        auto const middle = size / 2;

        auto* title = Label::create("Physics Lab", "goldFont.fnt");
        title->setScale(.8f);
        title->setPosition(middle.width, middle.height + 45);
        this->addChild(title);

        m_bar = ProgressBar::create(0.f, ProgressBar::Style::Solid);
        m_bar->setAnchorPoint({ .5f, .5f });
        m_bar->setPosition(middle);
        this->addChild(m_bar);

        m_count = Label::create("", "bigFont.fnt");
        m_count->setScale(.35f);
        m_count->setPosition(middle.width, middle.height - 24);
        this->addChild(m_count);

        m_test = Label::create("", "chatFont.fnt");
        m_test->setScale(.6f);
        m_test->setColor({ 170, 170, 175 });
        m_test->setPosition(middle.width, middle.height - 44);
        this->addChild(m_test);

        auto* hint = Label::create("Esc stops. Finished tests are kept.", "chatFont.fnt");
        hint->setScale(.55f);
        hint->setColor({ 120, 120, 125 });
        hint->setPosition(middle.width, 22);
        this->addChild(hint);

        this->setTouchEnabled(true);
        return true;
    }

    // In front of everything: clicks must not reach the menus and levels underneath, unless a test clicks itself.
    void registerWithTouchDispatcher() override { CCTouchDispatcher::get()->addTargetedDelegate(this, -100000000, true); }
    bool ccTouchBegan(CCTouch*, CCEvent*) override { return !Lab::get().passInput; }

public:
    static CoverLayer* create() {
        auto* ret = new CoverLayer();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    void refresh(Runner const& runner) {
        auto const* test = runner.test();
        if (!test || test->id == m_shown) return;
        m_shown = test->id;
        m_bar->updateProgress(100.f * runner.finishedTests() / std::max(1, runner.total()));
        m_count->setString(fmt::format("{} / {}", runner.finishedTests(), runner.total()).c_str());
        m_test->setString(fmt::format("{}   {}", test->id, test->title).c_str());
    }
};

Ref<CoverLayer>& current() {
    static auto& cover = *new Ref<CoverLayer>();     // never destroyed: the game's own objects are gone before ours at exit
    return cover;
}

}

void Cover::show() {
    hide();
    current() = CoverLayer::create();
    if (current()) OverlayManager::get()->addChild(current(), 1000);
}

void Cover::refresh(Runner const& runner) {
    if (current()) current()->refresh(runner);
}

void Cover::hide() {
    if (current()) current()->removeFromParent();
    current() = nullptr;
}

}
