#include "Level.hpp"

using namespace geode::prelude;

namespace memleak {
    GameObject* g_planet[3] = {nullptr, nullptr, nullptr};
    GameObject* g_marker[3] = {nullptr, nullptr, nullptr};
    GameObject* g_gate[2] = {nullptr, nullptr};

    namespace {
        GameObject* findInGroup(GJBaseGameLayer* l, int group, int objectID) {
            if (auto arr = l->getGroup(group)) {
                for (auto obj : CCArrayExt<GameObject*>(arr))
                    if (obj && obj->m_objectID == objectID) return obj;
            }
            if (l->m_objects) {
                for (auto obj : CCArrayExt<GameObject*>(l->m_objects))
                    if (obj && obj->m_objectID == objectID && obj->belongsToGroup(group)) return obj;
            }
            return nullptr;
        }
    }

    void findObjects(GJBaseGameLayer* l) {
        for (int i = 0; i < 3; i++) {
            g_planet[i] = findInGroup(l, PLANET_GROUPS[i], 1816);
            g_marker[i] = findInGroup(l, MARKER_GROUPS[i], 3807);
        }
        g_gate[0] = g_gate[1] = nullptr;
        if (auto arr = l->getGroup(407)) {
            for (auto obj : CCArrayExt<GameObject*>(arr)) {
                if (obj && obj->m_objectID == 1816) {
                    if (!g_gate[0]) g_gate[0] = obj;
                    else if (!g_gate[1]) g_gate[1] = obj;
                }
            }
        }
    }

    int foundCount() {
        int n = 0;
        for (int i = 0; i < 3; i++) n += (g_planet[i] ? 1 : 0) + (g_marker[i] ? 1 : 0);
        return n;
    }

    GameObjectPhysics const* physicsFor(GJBaseGameLayer* l, int i) {
        for (auto const& [key, ph] : l->m_gameState.m_gameObjectPhysics) {
            if (ph.m_gameObject && (ph.m_gameObject == g_planet[i] || ph.m_gameObject->belongsToGroup(PLANET_GROUPS[i])))
                return &ph;
        }
        return nullptr;
    }

    float playerX(GJBaseGameLayer* l) {
        return l->m_player1 ? l->m_player1->getPositionX() : 0.f;
    }

    bool inPlanetArea(GJBaseGameLayer* l) {
        float px = playerX(l);
        return px > 31000.f && px < 36500.f;
    }

    int item(GJBaseGameLayer* l, int id) {
        return l->m_effectManager ? l->m_effectManager->countForItem(id) : 0;
    }

    void setItem(GJBaseGameLayer* l, int id, int value) {
        if (!l->m_effectManager) return;
        l->m_effectManager->updateCountForItem(id, value);
        auto& pm = l->m_effectManager->m_persistentItemCountMap;
        if (pm.find(id) != pm.end()) pm[id] = value;
        l->updateCounters(id, value);
    }
}
