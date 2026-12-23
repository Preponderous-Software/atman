// The play milestones the browser game announces: each one once, in order, at
// the tick the autopilot's game first reaches it, and none for what a loaded
// save already had.
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "sim/autopilot.h"
#include "sim/milestones.h"

using namespace atman;

int main() {
    World w = newWorld(1);
    Autopilot pilot;
    Milestones milestones;
    milestones.start(milestonesReached(w));
    std::vector<std::string> said;
    std::vector<World> at;
    const auto announce = [&](const char* id) {
        said.push_back(id);
        at.push_back(w);
        std::printf("%s at %.0f s\n", id, static_cast<double>(w.tick) / kTickRate);
    };
    const int64_t limit = 3LL * 24 * 60 * 60 * kTickRate;
    for (int64_t t = 0; t < limit && !playthroughDone(w); ++t) {
        tick(w, pilot.next(w));
        milestones.watch(milestonesReached(w), announce);
    }
    const std::vector<std::string> all(std::begin(kMilestoneIds), std::end(kMilestoneIds));
    CHECK(said == all);
    if (said != all) {
        TEST_MAIN_END();
    }
    // Each at its own moment, and not before.
    CHECK(at[0].questDone[0] || at[0].questDone[1]);
    CHECK(at[1].potsMade == 1);
    int seen = 0;
    for (const Coil& c : at[2].coils) seen += c.seenThrough ? 1 : 0;
    CHECK(seen == 1);
    CHECK(at[3].sleep == Sleep::Dream);
    CHECK(at[4].after && at[4].day == 1 && at[4].sleep == Sleep::Awake);
    CHECK(at[4].tick > at[3].tick);  // on waking, after the night

    // Never twice, and a new game in the same sitting adds nothing again.
    milestones.watch(milestonesReached(w), announce);
    milestones.watch(milestonesReached(newWorld(1)), announce);
    milestones.watch(milestonesReached(w), announce);
    CHECK(said.size() == all.size());

    // A loaded save announces only what comes after it.
    Milestones resumed;
    resumed.start(milestonesReached(at[1]));
    std::vector<std::string> later;
    resumed.watch(milestonesReached(at[1]), [&](const char* id) { later.push_back(id); });
    CHECK(later.empty());
    resumed.watch(milestonesReached(w), [&](const char* id) { later.push_back(id); });
    CHECK(later == std::vector<std::string>(all.begin() + 2, all.end()));
    TEST_MAIN_END();
}
