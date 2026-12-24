// The button in the main menu.
#include "ui/Panel.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>

using namespace geode::prelude;

class $modify(LabMenu, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        NodeIDs::provideFor(this);
        auto* menu = this->getChildByID("bottom-menu");
        if (!menu) return true;
        auto* sprite = CircleButtonSprite::createWithSprite("flask.png"_spr, 1.f, CircleBaseColor::Green, CircleBaseSize::MediumAlt);
        auto* button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(LabMenu::onPhysicsLab));
        button->setID("open"_spr);
        menu->addChild(button);
        menu->updateLayout();
        return true;
    }

    void onPhysicsLab(CCObject*) { lab::Panel::open(); }
};
