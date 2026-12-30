// Every hook into the game's physics. They only do something while a test or a recording is on.
//
// Log lines written here (P = player number, U = unique id of an object, 0 = none). A call that moves the player or
// changes his speed is followed by a second line with the same tag and ">": P [x OLD NEW] [y OLD NEW] [v OLD NEW]
//   vy P VALUE TYPE [RESULT]         setYVelocity; RESULT only if it differs from VALUE
//   sol P U RET SKIP [x ..] [y ..] [v ..] [r X Y W H]   collidedWithObjectInternal; the rect if it is not the object's own
//   slp> P U FORCED, slp P U FORCED [x ..] [y ..] [v ..]   collidedWithSlopeInternal, before and after
//   pre P U RET SLOPE                preSlopeCollision and the potential slope it leaves
//   gnd P U NOTFLIPPED  head P       hitGround, didHitHead            fal P RET     playerIsFallingBugged, when it changed
//   flp P FLIP NOEFF                 PlayerObject::flipGravity        scale P ON NOEFF   togglePlayerScale
//   btn DOWN BUTTON P1               handleButton                     push/rel P BUTTON
//   tch P U  ring P U SKIP           playerTouchedRing, ringJump      dash P U  undash P
//   bst P V  prp P V NOEFF TYPE  bmp P V TYPE NOEFF U                 boost, propell and bumpPlayer
//   tp P U  frc P ROT MOD MIN MAX    teleportPlayer, redirectPlayerForce
//   rg P MOVE GROUND EDIT X Y OVER DONT  rotateGameplay               cpy P FROM  rst P  copyAttributes, resetObject
//   dual ON U P  dual> ON  mode P U  toggleDualMode, playerWillSwitchMode;   rep1/rep2 values after checkRepellPlayer
//   cr P RET                         checkCollisions returned something else than 0
//   die P U ID OUTER  win X Y  complete   destroyPlayer (OUTER: the object is tested as an oriented box), end animation, levelComplete
//   tw V                             updateTimeWarp
//   shk X Y FLOOR                    the shake's way after updateCamera, and getMinPortalY (channel shake)
// With the channel: ph NAME ... (phases), rlv RET ... (queue), rects ... (rects), obb ... (obb), delta ..., n STEPS LENGTH*60 (frames), seeds ... (rand)
#include "Lab.hpp"
#include "Recorder.hpp"
#include "Shake.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GJEffectManager.hpp>
#include <Geode/modify/GJGameState.hpp>
#include <Geode/modify/OBB2D.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>

using namespace geode::prelude;
using lab::Lab;

namespace {

// The number of the player if this call belongs into the log, else 0.
int logged(PlayerObject* player) {
    auto& lab = Lab::get();
    return lab.logging() ? lab.who(player) : 0;
}

// Remembers where the player is and how fast, to log what a call changed.
struct Motion {
    PlayerObject* player;
    CCPoint at = player->m_obPosition;
    double vy = player->m_yVelocity;

    bool changed() const { return player->m_obPosition.x != at.x || player->m_obPosition.y != at.y || player->m_yVelocity != vy; }
    void changes(lab::Line& out) const {
        if (player->m_obPosition.x != at.x) out << "x" << at.x << player->m_obPosition.x;
        if (player->m_obPosition.y != at.y) out << "y" << at.y << player->m_obPosition.y;
        if (player->m_yVelocity != vy) out << "v" << vy << player->m_yVelocity;
    }
};

// Announces a call of one of the player's functions, and says at its end what it changed.
struct Call : Motion {
    char const* tag;
    int const p;

    template <class... Args>
    Call(PlayerObject* player, char const* tag, Args const&... args) : Motion { player }, tag(tag), p(logged(player)) {
        if (!p) return;
        auto out = Lab::get().line(tag);
        out << p;
        ((out << args), ...);
    }
    ~Call() {
        if (!p || !changed()) return;
        auto out = Lab::get().line(std::string(tag) + '>');
        out << p;
        changes(out);
    }
};

bool phases() { return Lab::get().logging(lab::Phases); }

}

class $modify(LabPlayer, PlayerObject) {
    void update(float dt) {
        auto& lab = Lab::get();
        int const p = lab.on() ? lab.who(this) : 0;
        if (!p) return PlayerObject::update(dt);
        if (phases()) lab.line("ph") << "update" << p << dt << m_totalTime;
        lab.beforeUpdate(this, dt);
        PlayerObject::update(dt);
        lab.sample("u", this);
    }

    void updateRotation(float dt) {
        if (phases()) Lab::get().line("ph") << "spin" << Lab::get().who(this) << dt;
        PlayerObject::updateRotation(dt);
    }

    void postCollision(float dt, bool betweenSteps) {
        auto& lab = Lab::get();
        int const p = lab.on() ? lab.who(this) : 0;
        if (!p) return PlayerObject::postCollision(dt, betweenSteps);
        if (phases()) lab.line("ph") << "post" << p << dt << betweenSteps;
        lab.sample("q", this);
        PlayerObject::postCollision(dt, betweenSteps);
        lab.sample("p", this);
    }

    void setYVelocity(double velocity, int type) {
        PlayerObject::setYVelocity(velocity, type);
        if (!Lab::get().testing()) return;
        if (int const p = logged(this)) {
            auto out = Lab::get().line("vy");
            out << p << velocity << type;
            if (m_yVelocity != velocity) out << m_yVelocity;
        }
        Lab::get().afterSetVelocity(this, type);
    }

    bool playerIsFallingBugged() {
        bool const falling = PlayerObject::playerIsFallingBugged();
        auto& last = Lab::get().falling;
        if (int const p = logged(this); p && (last[p] != falling || phases())) {
            last[p] = falling;
            Lab::get().line("fal") << p << falling;
        }
        return falling;
    }

    bool collidedWithObjectInternal(float dt, GameObject* object, CCRect rect, bool skipCheck) {
        int const p = logged(this);
        if (!p || !Lab::get().testing()) return PlayerObject::collidedWithObjectInternal(dt, object, rect, skipCheck);
        Motion const before { this };
        bool const hit = PlayerObject::collidedWithObjectInternal(dt, object, rect, skipCheck);
        auto out = Lab::get().line("sol");
        out << p << lab::uid(object) << hit << skipCheck;
        before.changes(out);
        if (!object || !rect.equals(object->m_objectRect)) out << "r" << rect.origin.x << rect.origin.y << rect.size.width << rect.size.height;
        return hit;
    }

    void collidedWithSlopeInternal(float dt, GameObject* object, bool forced) {
        int const p = logged(this);
        if (!p) return PlayerObject::collidedWithSlopeInternal(dt, object, forced);
        Motion const before { this };
        Lab::get().line("slp>") << p << lab::uid(object) << forced;
        PlayerObject::collidedWithSlopeInternal(dt, object, forced);
        auto out = Lab::get().line("slp");
        out << p << lab::uid(object) << forced;
        before.changes(out);
    }

    bool preSlopeCollision(float dt, GameObject* object) {
        bool const result = PlayerObject::preSlopeCollision(dt, object);
        if (int const p = logged(this)) Lab::get().line("pre") << p << lab::uid(object) << result << lab::uid(m_currentPotentialSlope);
        return result;
    }

    void hitGround(GameObject* object, bool notFlipped) {
        if (int const p = logged(this); p && Lab::get().testing()) Lab::get().line("gnd") << p << lab::uid(object) << notFlipped;
        PlayerObject::hitGround(object, notFlipped);
    }

    void didHitHead() {
        Call const call(this, "head");
        PlayerObject::didHitHead();
    }

    void flipGravity(bool flip, bool noEffects) {
        Call const call(this, "flp", flip, noEffects);
        PlayerObject::flipGravity(flip, noEffects);
    }

    void togglePlayerScale(bool enable, bool noEffects) {
        Call const call(this, "scale", enable, noEffects);
        PlayerObject::togglePlayerScale(enable, noEffects);
    }

    bool pushButton(PlayerButton button) {
        Call const call(this, "push", static_cast<int>(button));
        return PlayerObject::pushButton(button);
    }

    bool releaseButton(PlayerButton button) {
        Call const call(this, "rel", static_cast<int>(button));
        return PlayerObject::releaseButton(button);
    }

    void ringJump(RingObject* object, bool skipCheck) {
        Call const call(this, "ring", lab::uid(object), skipCheck);
        PlayerObject::ringJump(object, skipCheck);
    }

    void startDashing(DashRingObject* object) {
        Call const call(this, "dash", lab::uid(object));
        PlayerObject::startDashing(object);
    }

    void stopDashing() {
        Call const call(this, "undash");
        PlayerObject::stopDashing();
    }

    void boostPlayer(float yVelocity) {
        Call const call(this, "bst", yVelocity);
        PlayerObject::boostPlayer(yVelocity);
    }

    void propellPlayer(float yVelocity, bool noEffects, int objectType) {
        Call const call(this, "prp", yVelocity, noEffects, objectType);
        PlayerObject::propellPlayer(yVelocity, noEffects, objectType);
    }

    void bumpPlayer(float bumpMod, int objectType, bool noEffects, GameObject* object) {
        Call const call(this, "bmp", bumpMod, objectType, noEffects, lab::uid(object));
        PlayerObject::bumpPlayer(bumpMod, objectType, noEffects, object);
    }

    void redirectPlayerForce(float rotation, float modifier, float minimum, float maximum) {
        Call const call(this, "frc", rotation, modifier, minimum, maximum);
        PlayerObject::redirectPlayerForce(rotation, modifier, minimum, maximum);
    }

    void rotateGameplay(int moveDirection, int groundDirection, bool editVelocity, float velocityModX, float velocityModY, bool overrideVelocity, bool dontSlide) {
        Call const call(this, "rg", moveDirection, groundDirection, editVelocity, velocityModX, velocityModY, overrideVelocity, dontSlide);
        PlayerObject::rotateGameplay(moveDirection, groundDirection, editVelocity, velocityModX, velocityModY, overrideVelocity, dontSlide);
    }

    void copyAttributes(PlayerObject* player) {
        Call const call(this, "cpy", Lab::get().who(player));
        PlayerObject::copyAttributes(player);
    }

    void resetObject() {
        Call const call(this, "rst");
        PlayerObject::resetObject();
    }
};

class $modify(LabLayer, GJBaseGameLayer) {
    // Closer to the game than other mods' hooks, so that the log sees what the game itself gets.
    static void onModify(auto& self) {
        (void)self.setHookPriority("GJBaseGameLayer::update", Priority::VeryLate);
        (void)self.setHookPriority("GJBaseGameLayer::processCommands", Priority::VeryLate);
    }

    void update(float dt) {
        auto& lab = Lab::get();
        if (lab.layer() != this) return GJBaseGameLayer::update(dt);
        lab.frameStart(dt);
        GJBaseGameLayer::update(dt);
        lab.frameEnd();
    }

    // What a bypass puts in the place of getModifiedDelta (Eclipse Menu, TPSBypass.cpp of 2024), word for word: the length of a step and what it
    // gives back are float32.
    double bypassed(float dt) {
        float const step = 1.f / static_cast<float>(Lab::get().attempt.run().tps);
        if (m_resumeTimer > 0) {
            --m_resumeTimer;
            dt = 0.f;
        }
        auto const total = dt + m_extraDelta;
        auto const one = std::min(m_gameState.m_timeWarp, 1.f) * step;
        auto const made = std::round(total / one) * one;
        m_extraDelta = total - made;
        return static_cast<float>(made);
    }

    double getModifiedDelta(float dt) {
        auto& lab = Lab::get();
        double const result = lab.layer() == this && lab.testing() && lab.attempt.run().tps > 0 && lab.attempt.run().way == lab::Way::Call ? bypassed(dt) : GJBaseGameLayer::getModifiedDelta(dt);
        if (lab.layer() == this && lab.logging(lab::Frames)) lab.line("delta") << dt << result << m_extraDelta;
        return result;
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        auto& lab = Lab::get();
        if (lab.layer() != this) return GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        lab.stepStart(dt, isHalfTick, isLastTick);
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        lab.buttonsDone();
    }

    void processQueuedButtons(float dt, bool clearInputQueue) {
        auto& lab = Lab::get();
        if (lab.layer() == this && lab.logging(lab::Queue)) lab.line("ph") << "queue" << dt << clearInputQueue << m_queuedButtons.size() << m_timestamp;
        GJBaseGameLayer::processQueuedButtons(dt, clearInputQueue);
    }

    bool buttonIsRelevant(PlayerButtonCommand const& button) {
        bool const result = GJBaseGameLayer::buttonIsRelevant(button);
        auto& lab = Lab::get();
        if (lab.layer() == this && lab.logging(lab::Queue)) lab.line("rlv") << result << static_cast<int>(button.m_button) << button.m_isPush << button.m_isPlayer2 << button.m_timestamp;
        return result;
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        auto& lab = Lab::get();
        if (lab.layer() == this && lab.logging()) lab.line("btn") << down << button << isPlayer1;
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    int checkCollisions(PlayerObject* player, float dt, bool ignoreDamage) {
        if (Lab::get().layer() == this && phases()) Lab::get().line("ph") << "touch" << Lab::get().who(player) << dt << ignoreDamage;
        int const result = GJBaseGameLayer::checkCollisions(player, dt, ignoreDamage);
        auto& lab = Lab::get();
        if (lab.layer() != this) return result;
        if (int const p = logged(player); p && result != 0) lab.line("cr") << p << result;
        lab.sample("c", player);
        return result;
    }

    void checkRepellPlayer() {
        GJBaseGameLayer::checkRepellPlayer();
        auto& lab = Lab::get();
        if (lab.layer() != this || !m_gameState.m_isDualMode) return;
        lab.sample("rep", m_player1);
        lab.sample("rep", m_player2);
    }

    void playerTouchedRing(PlayerObject* player, RingObject* object) {
        if (int const p = logged(player)) Lab::get().line("tch") << p << lab::uid(object);
        GJBaseGameLayer::playerTouchedRing(player, object);
    }

    void teleportPlayer(TeleportPortalObject* object, PlayerObject* player) {
        auto& lab = Lab::get();
        if (lab.layer() != this || !player) return GJBaseGameLayer::teleportPlayer(object, player);
        Call const call(player, "tp", lab::uid(object));
        if (lab.logging(lab::Rand)) lab.seeds("teleport");
        GJBaseGameLayer::teleportPlayer(object, player);
        if (lab.logging(lab::Rand)) lab.seeds("teleported");
    }

    void toggleDualMode(GameObject* object, bool dual, PlayerObject* player, bool noEffects) {
        auto& lab = Lab::get();
        if (lab.layer() == this && lab.logging()) lab.line("dual") << dual << lab::uid(object) << lab.who(player);
        GJBaseGameLayer::toggleDualMode(object, dual, player, noEffects);
        if (lab.layer() == this && lab.logging()) lab.line("dual>") << m_gameState.m_isDualMode;
    }

    void playerWillSwitchMode(PlayerObject* player, GameObject* object) {
        if (int const p = logged(player)) Lab::get().line("mode") << p << lab::uid(object);
        GJBaseGameLayer::playerWillSwitchMode(player, object);
    }

    void processMoveActionsStep(float dt, bool visibleFrame) {
        if (Lab::get().layer() == this && phases()) Lab::get().line("ph") << "move" << dt << visibleFrame;
        GJBaseGameLayer::processMoveActionsStep(dt, visibleFrame);
    }

    void processRotationActions() {
        if (Lab::get().layer() == this && phases()) Lab::get().line("ph") << "rotate";
        GJBaseGameLayer::processRotationActions();
    }

    void processTransformActions(bool visibleFrame) {
        if (Lab::get().layer() == this && phases()) Lab::get().line("ph") << "scale" << visibleFrame;
        GJBaseGameLayer::processTransformActions(visibleFrame);
    }

    void checkSpawnObjects() {
        if (Lab::get().layer() == this && phases()) Lab::get().line("ph") << "cross";
        GJBaseGameLayer::checkSpawnObjects();
    }

    void updateCamera(float dt) {
        if (Lab::get().layer() == this && phases()) Lab::get().line("ph") << "camera" << dt;
        {
            lab::Shake::Hold const hold(this, dt);
            GJBaseGameLayer::updateCamera(dt);
        }
        // Where the picture was thrown, whoever threw it
        if (auto const& s = m_gameState; s.m_cameraShakeEnabled && Lab::get().layer() == this && Lab::get().logging(lab::Shaking)) {
            Lab::get().line("shk") << s.m_cameraShakeOffset.x << s.m_cameraShakeOffset.y << this->getMinPortalY();
        }
    }

    CCArray* staticObjectsInRect(CCRect rect, bool enabledGroups) {
        auto* found = GJBaseGameLayer::staticObjectsInRect(rect, enabledGroups);
        auto& lab = Lab::get();
        if (lab.layer() == this && lab.logging(lab::Rects)) {
            auto out = lab.line("rects");
            out << rect.origin.x << rect.origin.y << rect.size.width << rect.size.height << enabledGroups << (found ? found->count() : 0u);
            if (found) for (auto* object : CCArrayExt<GameObject*>(found)) out << lab::uid(object);
        }
        return found;
    }
};

class $modify(LabEffects, GJEffectManager) {
    void updateSpawnTriggers(float dt) {
        if (phases()) Lab::get().line("ph") << "spawn" << dt;
        GJEffectManager::updateSpawnTriggers(dt);
    }

    void postCollisionCheck() {
        if (phases()) Lab::get().line("ph") << "collisions";
        GJEffectManager::postCollisionCheck();
    }
};

class $modify(LabState, GJGameState) {
    void updateTweenActions(float dt) {
        if (phases()) Lab::get().line("ph") << "tween" << dt;
        GJGameState::updateTweenActions(dt);
    }
};

class $modify(LabBox, OBB2D) {
    bool overlaps1Way(OBB2D* other) {
        bool const result = OBB2D::overlaps1Way(other);
        auto& lab = Lab::get();
        if (lab.logging(lab::Obb) && other) lab.line("obb") << result << m_center.x << m_center.y << other->m_center.x << other->m_center.y;
        return result;
    }
};

class $modify(LabPlay, PlayLayer) {
    void resetLevel() {
        lab::Shake::attempt(this);
        PlayLayer::resetLevel();
        lab::Shake::label(this);
        auto& lab = Lab::get();
        if (!lab.testing()) return lab::Recorder::attempt(this);
        if (lab.layer() != this) return;
        if (lab.attempt.step() >= 0) {
            // The game restarted by itself, for example after its own death: this attempt is over.
            lab.line("note") << "reset by the game";
            lab.attempt.finish();
            return;
        }
        lab.afterReset();
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        auto& lab = Lab::get();
        // The spike the game checks itself with must always reach the original.
        if (lab.layer() != this || (object && object == m_anticheatSpike)) return PlayLayer::destroyPlayer(player, object);
        if (int const p = lab.ending() ? lab.who(player) : 0) lab.line("die") << p << lab::uid(object) << (object ? object->m_objectID : 0) << (object && object->m_shouldUseOuterOb);
        lab.attempt.onDeath();
        if (!lab.testing() || lab.attempt.run().death == lab::Death::Real) PlayLayer::destroyPlayer(player, object);
    }

    void onQuit() {
        if (!Lab::get().testing()) lab::Recorder::leave(this);
        PlayLayer::onQuit();
    }

    void checkForEnd() {
        if (Lab::get().layer() == this && phases()) Lab::get().line("ph") << "end?";
        PlayLayer::checkForEnd();
    }

    void updateTimeWarp(float timeWarp) {
        if (Lab::get().layer() == this && Lab::get().logging()) Lab::get().line("tw") << timeWarp;
        PlayLayer::updateTimeWarp(timeWarp);
    }

    void playEndAnimationToPos(CCPoint position) {
        if (Lab::get().layer() == this && Lab::get().logging()) Lab::get().line("win") << position.x << position.y;
        PlayLayer::playEndAnimationToPos(position);
    }

    void levelComplete() {
        auto& lab = Lab::get();
        if (lab.layer() != this) return PlayLayer::levelComplete();
        lab.line("complete");
        if (!lab.testing()) return PlayLayer::levelComplete();
        lab.attempt.finish();
    }
};
