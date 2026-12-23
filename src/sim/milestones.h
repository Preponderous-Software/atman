// Play milestones: how far a player has got, in the order they are met. The
// rules know nothing about them; the browser game watches the world and tells
// the arcade's page about each one once (app/web_main.cpp).
#pragma once

#include "sim/world.h"

namespace atman {

constexpr const char* kMilestoneIds[] = {"first-chore", "first-pot", "rope-seen", "first-dream", "after-mode"};

inline bool anyChoreDone(const World& w) {
    for (bool done : w.questDone)
        if (done) return true;
    return false;
}

inline bool anyRopeSeenThrough(const World& w) {
    for (const Coil& c : w.coils)
        if (c.seenThrough) return true;
    return false;
}

// The ones this world has reached: bit i for kMilestoneIds[i].
inline unsigned milestonesReached(const World& w) {
    const bool reached[] = {
        anyChoreDone(w),
        w.potsMade > 0,
        anyRopeSeenThrough(w),
        w.sleep == Sleep::Dream || w.codex[static_cast<int>(CodexId::Dream)],
        w.after && w.sleep == Sleep::Awake};  // woken into the morning after
    unsigned bits = 0, bit = 1;
    for (bool r : reached) {
        if (r) bits |= bit;
        bit <<= 1;
    }
    return bits;
}

class Milestones {
public:
    // What a loaded save had already reached was earned in an earlier sitting.
    void start(unsigned reached) { announced_ |= reached; }
    // Calls announce(id) for each milestone reached for the first time.
    template <class Announce>
    void watch(unsigned reached, Announce announce) {
        const unsigned fresh = reached & ~announced_;
        announced_ |= reached;
        unsigned bit = 1;
        for (const char* id : kMilestoneIds) {
            if (fresh & bit) announce(id);
            bit <<= 1;
        }
    }

private:
    unsigned announced_ = 0;
};

}  // namespace atman
