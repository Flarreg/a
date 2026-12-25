// MemLeak Logger v1.1 (Geode 6.1.0, GD 2.2091): read-only diagnostics for MEMORY LEAK.
// Writes one CSV row per physics tick while the player is between X 31000 and 36500,
// plus a row on every reset/respawn. Changes nothing in the game.
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <ctime>
#include <string>

using namespace geode::prelude;

namespace {
    std::string g_buf;
    std::string g_pathStr;
    asp::fs::Path g_path;
    bool g_active = false;
    long long g_tick = 0;
    double g_time = 0.0;
    size_t g_rowsSinceFlush = 0;

    GameObject* g_planet[3] = {nullptr, nullptr, nullptr};   // collision blocks in groups 397, 400, 403
    GameObject* g_marker[3] = {nullptr, nullptr, nullptr};   // hidden markers in groups 421, 428, 431
    GameObject* g_gate[2] = {nullptr, nullptr};               // collision blocks in group 407

    void flush() {
        if (!g_active) return;
        (void)geode::utils::file::writeString(g_path, g_buf);
        g_rowsSinceFlush = 0;
    }

    int item(GJBaseGameLayer* l, int id) {
        return l->m_effectManager ? l->m_effectManager->countForItem(id) : 0;
    }

    void findObjects(GJBaseGameLayer* l) {
        for (int i = 0; i < 3; i++) { g_planet[i] = nullptr; g_marker[i] = nullptr; }
        g_gate[0] = g_gate[1] = nullptr;
        if (!l->m_objects) return;
        const int pg[3] = {397, 400, 403};
        const int mg[3] = {421, 428, 431};
        for (auto obj : CCArrayExt<GameObject*>(l->m_objects)) {
            if (!obj) continue;
            for (int i = 0; i < 3; i++) {
                if (obj->m_objectID == 1816 && obj->belongsToGroup(pg[i])) g_planet[i] = obj;
                if (obj->m_objectID == 3807 && obj->belongsToGroup(mg[i])) g_marker[i] = obj;
            }
            if (obj->m_objectID == 1816 && obj->belongsToGroup(407)) {
                if (!g_gate[0]) g_gate[0] = obj; else if (!g_gate[1]) g_gate[1] = obj;
            }
        }
    }

    void addPos(GameObject* o) {
        if (o) g_buf += fmt::format(",{:.6f},{:.6f}", o->getPositionX(), o->getPositionY());
        else g_buf += ",,";
    }

    void writeRow(GJBaseGameLayer* l, char const* tag, float dt, int flags) {
        if (!g_active) return;
        float px = l->m_player1 ? l->m_player1->getPositionX() : 0.f;
        float py = l->m_player1 ? l->m_player1->getPositionY() : 0.f;
        g_buf += fmt::format("{},{},{:.6f},{:.8f},{},{:.4f},{:.4f},{},{},{},{}",
            tag, g_tick, g_time, dt, flags, px, py,
            item(l, 574), item(l, 629), item(l, 628), item(l, 2003));
        for (int i = 0; i < 3; i++) addPos(g_planet[i]);
        for (int i = 0; i < 3; i++) addPos(g_marker[i]);
        for (int i = 0; i < 2; i++) addPos(g_gate[i]);
        g_buf += '\n';
        if (++g_rowsSinceFlush >= 2000) flush();
    }
}

class $modify(MLPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        flush();
        g_buf.clear();
        g_buf += "tag,tick,time,dt,flags,player_x,player_y,i574,i629,i628,i2003,"
                 "x397,y397,x400,y400,x403,y403,mx421,my421,mx428,my428,mx431,my431,gx_a,gy_a,gx_b,gy_b\n";
        g_path = Mod::get()->getSaveDir();
        g_path /= fmt::format("memleak_{}.csv", (long long)std::time(nullptr));
        g_pathStr = g_path.string();
        g_active = true;
        g_tick = 0; g_time = 0.0;
        findObjects(this);
        flush();
        int found = (g_planet[0] ? 1 : 0) + (g_planet[1] ? 1 : 0) + (g_planet[2] ? 1 : 0)
                  + (g_marker[0] ? 1 : 0) + (g_marker[1] ? 1 : 0) + (g_marker[2] ? 1 : 0);
        Notification::create(fmt::format("MemLeak Logger recording ({}/6 objects found)", found),
                             found == 6 ? NotificationIcon::Success : NotificationIcon::Warning)->show();
        log::info("MemLeak Logger writing to {}", g_pathStr);
        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        findObjects(this);
        writeRow(this, "reset", 0.f, 0);
        flush();
    }

    void onQuit() {
        flush();
        g_active = false;
        g_buf.clear();
        PlayLayer::onQuit();
    }
};

class $modify(MLLayer, GJBaseGameLayer) {
    // Called once per physics step (240 per second), independent of FPS.
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        if (!g_active || !PlayLayer::get()) return;
        g_tick++; g_time += dt;
        float px = m_player1 ? m_player1->getPositionX() : 0.f;
        if (px > 31000.f && px < 36500.f)
            writeRow(this, "t", dt, (isHalfTick ? 1 : 0) | (isLastTick ? 2 : 0));
    }
};
