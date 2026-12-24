#include "Words.hpp"

using namespace geode::prelude;

namespace lab {
namespace {

std::uint64_t raw(float v) { return bitsOf(v); }
std::uint64_t raw(double v) { return bitsOf(v); }
std::uint64_t raw(bool v) { return v ? 1 : 0; }
std::uint64_t raw(int v) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(v)); }

template <class T>
constexpr Kind kindOf() {
    if constexpr (std::same_as<T, float>) return Kind::F32;
    else if constexpr (std::same_as<T, double>) return Kind::F64;
    else return Kind::Int;
}

// Values that are plain members: log name, member, offset in the Windows build of 2.2091 (from the physics reference).
#define LAB_PLAYER_MEMBERS(W) \
    W(vy, m_yVelocity, 0x9a8) W(G, m_isOnGround, 0x9c9) W(G2, m_touchingGround, 0xa14) \
    W(H, m_jumpBuffered, 0x98d) W(S, m_stateRingJump, 0x98e) W(Hm, m_stateJumpBuffered, 0x991) W(Sm, m_statePreJump, 0x992) \
    W(Hb, m_touchedPad, 0x9a4) W(slotA, m_touchedRing, 0x993) W(slotB, m_touchedCustomRing, 0x994) W(slotC, m_touchedGravityPortal, 0x995) \
    W(slotD, m_brokeBlockSincePress, 0x996) W(ringPress, m_ringJumpedSincePress, 0x7e8) \
    W(rising, m_isRising, 0xa24) W(accel, m_isAccelerating, 0x95a) W(upside, m_isUpsideDown, 0x9c7) W(left, m_isGoingLeft, 0x9ca) \
    W(sideways, m_isSideways, 0x9cb) W(size, m_vehicleSize, 0x9f8) W(speed, m_playerSpeed, 0x9fc) W(mult, m_speedMultiplier, 0x7c0) \
    W(jump, m_yStart, 0x7c8) W(grav, m_gravity, 0x7d0) W(gravMod, m_gravityMod, 0xb8c) W(charge, m_accelerationOrSpeed, 0x838) \
    W(dash, m_isDashing, 0x9ec) W(dashX, m_dashX, 0x570) W(dashY, m_dashY, 0x578) W(dashAngle, m_dashAngle, 0x580) \
    W(dead, m_isDead, 0x9c8) W(locked, m_isLocked, 0xa32) W(noControls, m_controlsDisabled, 0xa33) W(noInputs, m_inputsLocked, 0xbd0) \
    W(flipT, m_lastFlipTime, 0x808) W(modeT, m_gameModeChangedTime, 0x7e0) W(spiderT, m_lastSpiderFlipTime, 0x828) W(landT, m_lastLandTime, 0xa18) \
    W(slopeStart, m_slopeStartTime, 0x598) W(onSlope, m_isOnSlope, 0x9b8) W(wasSlope, m_wasOnSlope, 0x9b9) W(slopeVel, m_slopeVelocity, 0x9bc) \
    W(slopeRatio, m_currentSlopeYVelocity, 0x940) W(slopeRot, m_slopeRotation, 0x938) W(slopeOff, m_slopeCenterOffset, 0x688) \
    W(slopeDown, m_slopeIsDownhill, 0x694) W(slopeTop, m_isCurrentSlopeTop, 0x95b) W(snapY, m_lastSlopeSnapY, 0x948) \
    W(slopeId, m_collidingWithSlopeId, 0x690) W(head, m_collidedTopMinY, 0x960) W(foot, m_collidedBottomMaxY, 0x968) \
    W(topId, m_lastCollisionTop, 0x5d4) W(bottomId, m_lastCollisionBottom, 0x5d0) W(prevTopId, m_prevCollisionTop, 0x5e4) W(prevBottomId, m_prevCollisionBottom, 0x5e0) \
    W(follow, m_isCollidingWithSlope, 0x660) W(gvNow, m_groundYVelocity, 0x630) W(gvPrev, m_yVelocityRelated, 0x638) W(snapDist, m_snapDistance, 0x840) \
    W(cJ, m_stateNoAutoJump, 0xb7c) W(cD, m_stateDartSlide, 0xb80) W(cH, m_stateHitHead, 0xb84) W(cF, m_stateFlipGravity, 0xb88) W(cForce, m_stateForce, 0xb90) \
    W(revDebt, m_maybeReverseSpeed, 0x9d8) W(revStep, m_reverseSyncStep, 0x9e0) W(spin, m_rotationSpeed, 0x728) W(oob, m_isOutOfBounds, 0xc40)

#ifdef GEODE_IS_WINDOWS
#define LAB_CHECK(name, member, offset) \
    static_assert(offsetof(PlayerObject, member) == offset, "PlayerObject::" #member " is not where the physics reference has it");
LAB_PLAYER_MEMBERS(LAB_CHECK)
#endif

enum : std::size_t {
#define LAB_INDEX(name, member, offset) P_##name,
    LAB_PLAYER_MEMBERS(LAB_INDEX)
    P_x, P_y, P_mode, P_rot, P_snapped, P_slope, P_potSlope,
    P_ground,
    P_count
};
static_assert(P_count == PlayerWords);

int modeBits(PlayerObject* p) {
    return p->m_isShip | p->m_isBall << 1 | p->m_isBird << 2 | p->m_isDart << 3 | p->m_isRobot << 4 | p->m_isSpider << 5 | p->m_isSwing << 6;
}

}

std::array<Word, PlayerWords> const playerWords {{
#define LAB_WORD(name, member, offset) { #name, kindOf<decltype(PlayerObject::member)>() },
    LAB_PLAYER_MEMBERS(LAB_WORD)
    { "x", Kind::F32 }, { "y", Kind::F32 }, { "mode", Kind::Int }, { "rot", Kind::F32 },
    { "snapped", Kind::Int }, { "slope", Kind::Int }, { "potSlope", Kind::Int }, { "ground", Kind::Int },
}};

void readPlayer(PlayerObject* p, std::array<std::uint64_t, PlayerWords>& out) {
#define LAB_READ(name, member, offset) out[P_##name] = raw(p->member);
    LAB_PLAYER_MEMBERS(LAB_READ)
    out[P_x] = raw(p->m_obPosition.x);
    out[P_y] = raw(p->m_obPosition.y);
    out[P_mode] = raw(modeBits(p));
    out[P_rot] = raw(p->m_fRotationX);
    out[P_snapped] = raw(uid(p->m_objectSnappedTo));
    out[P_slope] = raw(uid(p->m_currentSlope));
    out[P_potSlope] = raw(uid(p->m_currentPotentialSlope));
    out[P_ground] = raw(uid(p->m_lastGroundObject));
}

namespace {

template <class T>
void assign(T& target, double number, std::optional<std::uint64_t> bits) {
    if constexpr (std::same_as<T, float>) target = bits ? std::bit_cast<float>(static_cast<std::uint32_t>(*bits)) : static_cast<float>(number);
    else if constexpr (std::same_as<T, double>) target = bits ? std::bit_cast<double>(*bits) : number;
    else target = static_cast<T>(bits ? static_cast<double>(*bits) : number);
}

}

bool writePlayer(PlayerObject* p, std::string_view word, double number, std::optional<std::uint64_t> bits) {
    if (word == "x" || word == "y") {
        // The game's own setter, so that its cached hitbox is thrown away like after any other move.
        CCPoint at = p->m_obPosition;
        assign(word == "x" ? at.x : at.y, number, bits);
        p->setPosition(at);
        return true;
    }
#define LAB_WRITE(name, member, offset) if (word == #name) { assign(p->member, number, bits); return true; }
    LAB_PLAYER_MEMBERS(LAB_WRITE)
    return false;
}

std::array<Word, LayerWords> const layerWords {{
    { "minY", Kind::F32 }, { "maxY", Kind::F32 }, { "zoom", Kind::F32 }, { "zoomTo", Kind::F32 }, { "camOffY", Kind::F32 }, { "camX", Kind::F32 },
    { "camY", Kind::F32 }, { "flyY", Kind::F32 }, { "flyTarget", Kind::F32 }, { "modeH", Kind::F32 }, { "portalY", Kind::F32 }, { "centerY", Kind::F32 },
    { "prevMax", Kind::F32 }, { "flyOn", Kind::Int }, { "freeMode", Kind::Int }, { "noGrid", Kind::Int }, { "staticY", Kind::F32 }, { "dualStatic", Kind::Int },
    { "warp", Kind::F32 }, { "warpNext", Kind::F32 }, { "channel", Kind::Int }, { "dual", Kind::Int }, { "unlink", Kind::Int }, { "levelTop", Kind::F32 },
    { "portal1", Kind::Int }, { "portal2", Kind::Int }, { "timeScale", Kind::F32 },
}};

void readLayer(GJBaseGameLayer* l, std::array<std::uint64_t, LayerWords>& out) {
    auto const& s = l->m_gameState;
    out = {
        raw(l->getMinPortalY()), raw(l->getMaxPortalY()), raw(s.m_cameraZoom), raw(s.m_targetCameraZoom), raw(s.m_cameraOffset.y), raw(s.m_cameraPosition.x),
        raw(s.m_cameraPosition.y), raw(s.m_flyCameraY), raw(s.m_flyCameraTargetY), raw(s.m_lastModeHeight), raw(s.m_portalY), raw(s.m_cameraCenterY),
        raw(s.m_maxPortalY), raw(s.m_flyGroundActive), raw(s.m_isFreeMode), raw(s.m_disableCameraGridSnap), raw(s.m_staticCameraActive.y), raw(s.m_dualStaticCamera),
        raw(s.m_timeWarp), raw(s.m_queuedTimeWarp), raw(s.m_currentChannel), raw(s.m_isDualMode), raw(s.m_unlinkDualGravity), raw(l->m_maxGameplayY),
        raw(uid(s.m_lastActivatedPortal1)), raw(uid(s.m_lastActivatedPortal2)), raw(CCDirector::get()->getScheduler()->getTimeScale()),
    };
}

std::array<Word, ObjectWords> const objectWords {{
    { "x", Kind::F64 }, { "y", Kind::F64 }, { "rot", Kind::F32 }, { "sx", Kind::F32 }, { "sy", Kind::F32 },
    { "rx", Kind::F32 }, { "ry", Kind::F32 }, { "rw", Kind::F32 }, { "rh", Kind::F32 }, { "stale", Kind::Int },
    { "off", Kind::Int }, { "cell", Kind::Int }, { "outer", Kind::Int }, { "act", Kind::Int }, { "used", Kind::Int },
}};

void readObject(GameObject* o, std::array<std::uint64_t, ObjectWords>& out) {
    auto* enhanced = typeinfo_cast<EnhancedGameObject*>(o);
    out = {
        raw(o->m_positionX), raw(o->m_positionY), raw(o->m_fRotationX), raw(o->m_scaleX), raw(o->m_scaleY),
        raw(o->m_objectRect.origin.x), raw(o->m_objectRect.origin.y), raw(o->m_objectRect.size.width), raw(o->m_objectRect.size.height), raw(o->m_isObjectRectDirty),
        raw(o->m_isGroupDisabled), raw(o->m_outerSectionIndex * 100000 + o->m_middleSectionIndex), raw(o->m_shouldUseOuterOb),
        raw(o->m_isActivated), raw(enhanced ? enhanced->m_activatedByPlayer1 | enhanced->m_activatedByPlayer2 << 1 : 0),
    };
}

std::string describe(std::span<Word const> words) {
    std::string out;
    for (auto const& w : words) {
        if (!out.empty()) out += ' ';
        out += w.name;
        out += w.kind == Kind::F32 ? ":f32" : w.kind == Kind::F64 ? ":f64" : ":int";
    }
    return out;
}

}
