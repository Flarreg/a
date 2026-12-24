// Hooks that keep the game's surroundings out of a test run: time, keyboard, pause, focus, stats. Idle otherwise.
#include "Session.hpp"

#include <Geode/modify/AppDelegate.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/modify/GameManager.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;
using lab::Session;

class $modify(LabScheduler, CCScheduler) {
    // Last in line: speed changes of other mods happen before and do not reach the test frames.
    static void onModify(auto& self) {
        (void)self.setHookPriority("cocos2d::CCScheduler::update", Priority::Last);
    }

    static void original(CCScheduler* self, float dt) { self->CCScheduler::update(dt); }

    void update(float dt) {
        auto& session = Session::get();
        if (session.active()) session.tick(this, &LabScheduler::original);
        else CCScheduler::update(dt);
    }
};

class $modify(LabKeyboard, CCKeyboardDispatcher) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("cocos2d::CCKeyboardDispatcher::dispatchKeyboardMSG", Priority::First);
    }

    bool dispatchKeyboardMSG(enumKeyCodes key, bool down, bool repeat, double time) {
        auto& session = Session::get();
        if (!session.active() || lab::Lab::get().passInput) return CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, time);
        if (key == KEY_Escape && down && !repeat) session.stop();
        return true;
    }
};

class $modify(LabPause, PlayLayer) {
    void pauseGame(bool unfocused) {
        if (!Session::get().active()) PlayLayer::pauseGame(unfocused);
    }
};

class $modify(LabStats, GameStatsManager) {
    void incrementStat(char const* key, int amount) {
        if (!Session::get().active()) GameStatsManager::incrementStat(key, amount);
    }
};

class $modify(LabManager, GameManager) {
    void reportAchievementWithID(char const* key, int percent, bool dontNotify) {
        if (!Session::get().active()) GameManager::reportAchievementWithID(key, percent, dontNotify);
    }

    // Leaving a test level: an empty scene until the next one. The menu would only cost time.
    void returnToLastScene(GJGameLevel* level) {
        if (Session::get().active()) CCDirector::get()->replaceScene(CCScene::create());
        else GameManager::returnToLastScene(level);
    }
};

class $modify(LabFocus, AppDelegate) {
    void applicationWillResignActive() {
        if (!Session::get().active()) AppDelegate::applicationWillResignActive();
    }

    void applicationDidEnterBackground() {
        if (!Session::get().active()) AppDelegate::applicationDidEnterBackground();
    }
};
