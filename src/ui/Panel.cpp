#include "Panel.hpp"
#include "game/Recorder.hpp"
#include "game/Session.hpp"

#include <algorithm>

using namespace geode::prelude;

namespace lab {
namespace {

constexpr float Width = 300;
constexpr float Height = 200;
constexpr ccColor3B Quiet { 165, 165, 175 };

void openFolder() {
    auto& session = Session::get();
    (void)file::createDirectoryAll(Session::folder());
    // After a crash the results of the finished tests are not in the zip yet.
    std::string error;
    if (session.status().unfinished) session.pack(error);
    file::openFolder(Session::folder());
}

class PanelPopup final : public Popup {
    bool init() {
        if (!Popup::init(Width, Height, "geode.loader/GE_square01.png")) return false;
        this->setTitle("Physics Lab");
        auto const status = Session::get().status();
        bool const complete = status.total > 0 && status.done == status.total;

        std::string head = fmt::format("{} tests", status.total);
        std::string more = "Takes 10 to 20 minutes. The screen stays covered while they run.";
        char const* button = "Run Tests";
        if (!status.problem.empty()) {
            head = "The tests can't run";
            more = status.problem;
        }
        else if (complete) {
            head = fmt::format("All {} tests are done", status.total);
            more = "Saved in physics-lab-results.zip";
            button = "Run Again";
        }
        else if (status.unfinished) {
            head = fmt::format("{} of {} tests are done", status.done, status.total);
            more = "The results so far are saved.";
            button = "Continue";
        }
        this->text(head, "bigFont.fnt", .45f, 47);
        this->text(more, "chatFont.fnt", .65f, 29)->setColor(Quiet);

        if (status.problem.empty()) {
            auto* run = CCMenuItemSpriteExtra::create(ButtonSprite::create(button, "goldFont.fnt", "GJ_button_01.png", .85f), this, menu_selector(PanelPopup::onRun));
            m_buttonMenu->addChildAtPosition(run, Anchor::Center, { 0, 2 });
        }

        auto* record = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(PanelPopup::onRecord), .6f);
        record->toggle(Recorder::on());
        m_buttonMenu->addChildAtPosition(record, Anchor::Left, { 32, -42 });
        auto* name = Label::create("Record my attempts", "bigFont.fnt");
        name->setScale(.38f);
        m_mainLayer->addChildAtPosition(name, Anchor::Left, { 50, -36 }, { 0, .5f });
        auto* about = Label::create("Saves each level's longest attempt, step by step.", "chatFont.fnt");
        about->setLimitLabelWidth(150, .55f, .3f);
        about->setColor(Quiet);
        m_mainLayer->addChildAtPosition(about, Anchor::Left, { 50, -49 }, { 0, .5f });

        auto* folderSprite = ButtonSprite::create("Folder", "bigFont.fnt", "geode.loader/GE_button_05.png", .8f);
        folderSprite->setScale(.6f);
        auto* folder = CCMenuItemSpriteExtra::create(folderSprite, this, menu_selector(PanelPopup::onFolder));
        m_buttonMenu->addChildAtPosition(folder, Anchor::Right, { -44, -42 });
        return true;
    }

    Label* text(std::string const& text, char const* font, float scale, float y) {
        auto* label = Label::create(text, font);
        label->setLimitLabelWidth(Width - 40, scale, .2f);
        m_mainLayer->addChildAtPosition(label, Anchor::Center, { 0, y });
        return label;
    }

    void onRun(CCObject*) {
        this->onClose(nullptr);
        std::string error;
        if (!Session::get().begin(error) && !error.empty()) createQuickPopup("Physics Lab", error, "OK");
    }

    void onRecord(CCObject*) { Recorder::set(!Recorder::on()); }
    void onFolder(CCObject*) { openFolder(); }

public:
    static PanelPopup* create() {
        auto* ret = new PanelPopup();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

}

void Panel::open() {
    if (auto* popup = PanelPopup::create()) popup->show();
}

void Panel::showResult(bool stopped, std::string const& problem) {
    auto const& runner = Session::get().runner();
    auto const& done = runner.progress().done;
    std::string text = stopped ? fmt::format("Stopped after <cy>{}</c> of {} tests.", done.size(), runner.total())
                               : fmt::format("<cg>All {} tests are done.</c>", runner.total());
    if (auto const lost = std::ranges::count_if(done, [](auto const& entry) { return entry.second != "ok"; }); lost > 0) {
        text += fmt::format("\n{} of them did not finish, the rest is fine.", lost);
    }
    if (auto it = done.find("SELF"); it != done.end() && it->second != "ok") {
        text += "\n<cr>The self check failed:</c> another mod seems to change the game's speed or physics. Turn it off and run the tests again.";
    }
    text += problem.empty() ? "\nThe results are in <cy>physics-lab-results.zip</c>." : "\n<cr>" + problem + "</c>";
    createQuickPopup("Physics Lab", text, "OK", "Folder", [](FLAlertLayer*, bool second) { if (second) openFolder(); });
}

}
