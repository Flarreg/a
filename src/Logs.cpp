#include "Logs.hpp"

#include "Level.hpp"
#include "Run.hpp"
#include "Settings.hpp"

#include <algorithm>
#include <ctime>
#include <vector>

using namespace geode::prelude;

namespace memleak {
    std::string g_tickLog, g_followLog, g_moveLog;

    namespace {
        std::string g_triggerLog;
        asp::fs::Path g_tickPath, g_followPath, g_movePath, g_triggerPath;
        std::vector<void*> g_loggedTriggers;
        size_t g_unsavedRows = 0;
        int g_rowsAfterRestart = 0;

        const int WORD_ITEMS[] = {415, 407, 421, 428, 431, 567, 553, 588, 597, 1108, 1110};

        void addPos(std::string& b, GameObject* o) {
            if (o) b += fmt::format(",{:.9g},{:.9g}", o->getPositionX(), o->getPositionY());
            else b += ",,";
        }

        void addPlanetState(std::string& b, GJBaseGameLayer* l) {
            for (int i = 0; i < 3; i++) {
                auto planet = g_planet[i];
                addPos(b, planet);
                if (planet) b += fmt::format(",{:.17g},{:.17g},{},{},{}", planet->m_positionX, planet->m_positionY,
                                             planet->m_innerSectionIndex, planet->m_middleSectionIndex, planet->m_outerSectionIndex);
                else b += ",,,,,";
                auto ph = physicsFor(l, i);
                if (ph) b += fmt::format(",{:.9g},{:.9g},{:.9g},{:.9g},{},{},{}",
                                         ph->m_velocity.x, ph->m_velocity.y, ph->m_direction.x, ph->m_direction.y,
                                         ph->m_lastUpdateStep, ph->m_exclusiveStep, ph->m_gameObject ? ph->m_gameObject->m_uniqueID : -1);
                else b += ",,,,,,,";
                if (planet) b += fmt::format(",{}{}{}{}", planet->m_isDisabled ? 1 : 0, planet->m_isDisabled2 ? 1 : 0,
                                             planet->m_isActivated ? 1 : 0, planet->m_isHide ? 1 : 0);
                else b += ",";
            }
        }

        std::string planetHeader() {
            std::string h;
            for (int g : PLANET_GROUPS)
                h += fmt::format(",x{0},y{0},px{0},py{0},sin{0},smid{0},sout{0},vx{0},vy{0},dx{0},dy{0},lus{0},exc{0},uid{0},flags{0}", g);
            return h;
        }

        template <size_t N>
        void addFloats(std::string& b, float const (&values)[N]) {
            for (float f : values) b += fmt::format(",{:.9g}", f);
        }
    }

    asp::fs::Path saveFile(std::string const& name) {
        auto p = Mod::get()->getSaveDir();
        p /= name;
        return p;
    }

    void startLogs() {
        auto stamp = (long long)std::time(nullptr);
        g_tickPath = saveFile(fmt::format("memleak_{}.csv", stamp));
        g_followPath = saveFile(fmt::format("memleak_{}_follow.csv", stamp));
        g_movePath = saveFile(fmt::format("memleak_{}_moves.csv", stamp));
        g_triggerPath = saveFile(fmt::format("memleak_{}_triggers.csv", stamp));

        g_tickLog = tickHeader();
        g_followLog = "call,tick,run_tick,phase,started,dt,group,objectKey,otherKey,controlId,unk,finished,doStart,startedFlag,processed" +
                      planetHeader() + "\n";
        g_moveLog = "tick,run_tick,phase,planet,count,dx,dy,lockPlayerY,px_before,py_before,px_after,py_after\n";
        g_triggerLog = "trigger_ptr,group,objectKey,otherKey,mode,acceleration,accelVar,maxSpeed,maxSpeedVar,startSpeed,startSpeedVar,"
                       "startDir,startDirVar,startSpeedRef,startDirRef,delay,delayVar,xOnly,yOnly,maxRange,maxRangeVar,maxRangeRef,"
                       "steer,steerVar,steerLowOn,steerLow,steerHighOn,steerHigh,speedLow,speedHigh,breakForce,breakAngle,breakSteer,"
                       "breakSteerLimit,targetDir,ignoreDisabled,rotateDir,rotOffset,nearAccel,nearAccelVar,nearDist,nearDistVar,"
                       "nearFriction,nearFrictionVar,friction,frictionVar,easing,easingVar,rotEasing,rotDeadZ,priority,exclusive,startMode,"
                       "p310,p311,p312,p313,p314,p315\n";
        g_loggedTriggers.clear();
    }

    void flushLogs() {
        if (!g_active) return;
        if (g_mode == Mode::Log) {
            (void)geode::utils::file::writeString(g_tickPath, g_tickLog);
            (void)geode::utils::file::writeString(g_followPath, g_followLog);
            (void)geode::utils::file::writeString(g_movePath, g_moveLog);
            (void)geode::utils::file::writeString(g_triggerPath, g_triggerLog);
        }
        g_unsavedRows = 0;
    }

    void clearLogs() {
        g_tickLog.clear();
        g_followLog.clear();
        g_moveLog.clear();
        g_triggerLog.clear();
    }

    std::string tickHeader() {
        return "tag,tick,run_tick,time,dt,flags,player_x,player_y,cam_x,cam_y,i574,i629,i628,i2003,sec_l,sec_r,sec_b,sec_t,"
               "i415,i407,i421,i428,i431,i567,i553,i588,i597,i1108,i1110,n_follow" + planetHeader() +
               ",mx421,my421,mpx421,mpy421,mx428,my428,mpx428,mpy428,mx431,my431,mpx431,mpy431,gx_a,gy_a,gx_b,gy_b,warp,warp_resets\n";
    }

    void writeTickRow(GJBaseGameLayer* l, std::string& b, char const* tag, float dt, int flags) {
        float px = playerX(l);
        float py = l->m_player1 ? l->m_player1->getPositionY() : 0.f;
        b += fmt::format("{},{},{},{:.9g},{:.9g},{},{:.9g},{:.9g},{:.9g},{:.9g},{},{},{},{}",
            tag, g_tick, g_runTick, g_time, dt, flags, px, py,
            l->m_gameState.m_cameraPosition.x, l->m_gameState.m_cameraPosition.y,
            item(l, ITEM_SEED), item(l, ITEM_CODE), item(l, 628), item(l, 2003));
        b += fmt::format(",{},{},{},{}", l->m_leftSectionIndex, l->m_rightSectionIndex, l->m_bottomSectionIndex, l->m_topSectionIndex);
        for (int id : WORD_ITEMS) b += fmt::format(",{}", item(l, id));
        b += fmt::format(",{}", l->m_gameState.m_advanceFollowInstances.size());
        addPlanetState(b, l);
        for (int i = 0; i < 3; i++) {
            addPos(b, g_marker[i]);
            if (g_marker[i]) b += fmt::format(",{:.17g},{:.17g}", g_marker[i]->m_positionX, g_marker[i]->m_positionY);
            else b += ",,";
        }
        for (int i = 0; i < 2; i++) addPos(b, g_gate[i]);
        b += fmt::format(",{:.6g},{}", l->m_gameState.m_timeWarp, g_warpResets);
        b += '\n';
    }

    void logTick(GJBaseGameLayer* l, float dt, int flags) {
        if (g_mode != Mode::Log) return;
        bool const inArea = inPlanetArea(l);
        if (!inArea && g_rowsAfterRestart <= 0) return;
        if (g_rowsAfterRestart > 0) g_rowsAfterRestart--;
        writeTickRow(l, g_tickLog, inArea ? "t" : "post", dt, flags);
        if (++g_unsavedRows >= 2000) flushLogs();
    }

    void logRestart(GJBaseGameLayer* l) {
        if (g_mode != Mode::Log) return;
        writeTickRow(l, g_tickLog, "reset", 0.f, 0);
        flushLogs();
        g_rowsAfterRestart = 12;
    }

    void logFollowStep(GJBaseGameLayer* l, AdvancedFollowInstance& instance, long long call, char const* phase, bool started, float dt) {
        g_followLog += fmt::format("{},{},{},{},{},{:.9g},{},{},{},{},{},{},{},{},{}",
            call, g_tick, g_runTick, phase, started ? 1 : 0, dt, instance.m_group, instance.m_objectKey,
            instance.m_otherObjectKey, instance.m_controlId, instance.m_relatedToGJGameStateUnkUint7,
            instance.m_finished ? 1 : 0, instance.m_doStart ? 1 : 0, instance.m_started ? 1 : 0, instance.m_processed ? 1 : 0);
        addPlanetState(g_followLog, l);
        g_followLog += '\n';
    }

    void logFollowTrigger(AdvancedFollowInstance& instance) {
        auto t = instance.m_gameObject;
        if (!t || std::find(g_loggedTriggers.begin(), g_loggedTriggers.end(), (void*)t) != g_loggedTriggers.end()) return;
        g_loggedTriggers.push_back((void*)t);

        auto& b = g_triggerLog;
        b += fmt::format("{},{},{},{},{}", (void*)t, instance.m_group, instance.m_objectKey, instance.m_otherObjectKey, t->m_followMode);
        addFloats(b, {t->m_acceleration, t->m_accelerationVariance, t->m_maxSpeed, t->m_maxSpeedVariance, t->m_startSpeed,
                      t->m_startSpeedVariance, t->m_startDirection, t->m_startDirectionVariance});
        b += fmt::format(",{},{},{:.9g},{:.9g},{},{},{:.9g},{:.9g},{},{:.9g},{:.9g},{},{:.9g},{},{:.9g}",
            t->m_startSpeedReference, t->m_startDirectionReference, t->m_delay, t->m_delayVariance,
            t->m_xOnly ? 1 : 0, t->m_yOnly ? 1 : 0, t->m_maxRange, t->m_maxRangeVariance, t->m_maxRangeReference,
            t->m_steerForce, t->m_steerForceVariance, t->m_steerForceLowEnabled ? 1 : 0, t->m_steerForceLow,
            t->m_steerForceHighEnabled ? 1 : 0, t->m_steerForceHigh);
        addFloats(b, {t->m_speedRangeLow, t->m_speedRangeHigh, t->m_breakForce, t->m_breakAngle, t->m_breakSteerForce,
                      t->m_breakSteerSpeedLimit});
        b += fmt::format(",{},{},{},{:.9g}", t->m_targetDirection ? 1 : 0, t->m_ignoreDisabled ? 1 : 0,
                         t->m_rotateDirection ? 1 : 0, t->m_rotationOffset);
        addFloats(b, {t->m_nearAcceleration, t->m_nearAccelerationVariance, t->m_nearDistance, t->m_nearDistanceVariance,
                      t->m_nearFriction, t->m_nearFrictionVariance, t->m_friction, t->m_frictionVariance, t->m_easing,
                      t->m_easingVariance, t->m_rotateEasing, t->m_rotateDeadZ});
        b += fmt::format(",{},{},{}", t->m_priority, t->m_exclusive ? 1 : 0, t->m_startMode);
        addFloats(b, {t->m_property310, t->m_property311, t->m_property312, t->m_property313, t->m_property314, t->m_property315});
        b += '\n';
    }

    void appendResult(std::string const& line) {
        auto path = saveFile("results.csv");
        auto old = geode::utils::file::readString(path);
        std::string s = old.isOk() ? old.unwrap() : std::string();
        if (s.empty())
            s = "index,seed,mode,turbo,gate_tick,gate_player_x,"
                "x397,y397,x400,y400,x403,y403,mx421,my421,mx428,my428,mx431,my431,"
                "best_maxabs,best_perm,pass,frozen397,frozen400,frozen403,lfsr_state,unix_time\n";
        s += line;
        (void)geode::utils::file::writeString(path, s);
    }
}
