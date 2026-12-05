#include "save/save.h"

#include <cmath>
#include <utility>

#include "strata/blobsave/bytes.hpp"
#include "strata/blobsave/container.hpp"
#include "strata/blobsave/slot.hpp"

namespace blobsave = strata::blobsave;

namespace atman {

namespace {

// Kindling's container (strata::blobsave): the magic, the versions still
// read, and a checksum over the payload.
const blobsave::Format kFormat{{'A', 'T', 'M', 'A', 'N', 'S', 'A', 'V'}, 1, kSaveVersion, blobsave::Checksum::Payload};

using Writer = blobsave::Writer;
using Reader = blobsave::Reader;

// The codex pages a format version holds: version 1 had the first three.
constexpr int kVersion1Codex = 3;

// One description of the save's fields, used both ways. `version` is the
// format being read; writing is always kSaveVersion.
template <class IO>
struct Fields {
    IO& io;
    uint32_t version = kSaveVersion;

    template <class T>
    void v(T& x) { io.value(x); }
    void world(World& w) {
        v(w.seed);
        v(w.tick);
        v(w.player.x);
        v(w.player.z);
        v(w.player.yaw);
        v(w.player.pitch);
        v(w.needs.thirst);
        v(w.needs.hunger);
        v(w.needs.tiredness);
        v(w.standing);
        for (bool& d : w.questDone) v(d);
        v(w.lampLit);
        v(w.fear);
        v(w.fearRetired);
        for (Coil& c : w.coils) {
            v(c.seenThrough);
            v(c.gaze);
        }
        const int pages = version >= 2 ? kCodexCount : kVersion1Codex;
        for (int i = 0; i < pages; ++i) v(w.codex[static_cast<size_t>(i)]);
        for (Pot& p : w.pots) {
            v(p.made);
            v(p.broken);
            v(p.form);
            for (char& ch : p.name) v(ch);
        }
        v(w.potsMade);
        v(w.throwing.active);
        v(w.throwing.form);
        v(w.throwing.seconds);
        v(w.naming);
        v(w.clayLens);
        v(w.carry);
        v(w.day);
        v(w.wokeTick);
        v(w.after);
        if (version < 2) return;  // a version 1 save was made awake, before chapter 3 existed
        v(w.sleep);
        v(w.sleptTick);
    }
};

// What a decoded world must look like before the rules may run on it.
bool plausible(const World& w, std::string* error) {
    auto fail = [error](const char* why) {
        if (error) *error = why;
        return false;
    };
    const float floats[] = {w.player.x, w.player.z, w.player.yaw, w.player.pitch, w.needs.thirst, w.needs.hunger,
                            w.needs.tiredness, w.fear, w.throwing.seconds};
    for (float f : floats)
        if (!std::isfinite(f)) return fail("a number in the save is not finite");
    for (const Coil& c : w.coils)
        if (!std::isfinite(c.gaze)) return fail("a number in the save is not finite");
    if (w.tick < 0 || w.day < 0 || w.wokeTick < -1 || w.wokeTick > w.tick) return fail("the clock is impossible");
    if (w.potsMade < 0 || w.potsMade > valley::kBoardSlots) return fail("more pots than the board holds");
    if (w.naming < -1 || w.naming >= w.potsMade) return fail("naming a pot that was never made");
    auto formOk = [](Form f) { return static_cast<int>(f) >= 0 && static_cast<int>(f) < kFormCount; };
    if (!formOk(w.throwing.form)) return fail("an unknown form on the wheel");
    for (int i = 0; i < valley::kBoardSlots; ++i) {
        const Pot& p = w.pots[static_cast<size_t>(i)];
        if (!formOk(p.form)) return fail("a pot of an unknown form");
        if (p.made != (i < w.potsMade)) return fail("the drying board does not match the pots made");
        if (p.name.back() != 0) return fail("a pot's name has no end");
        for (char c : p.name)
            if (c != 0 && (c < 32 || c > 126)) return fail("a pot's name is not plain text");
    }
    if (static_cast<int>(w.carry) < 0 || static_cast<int>(w.carry) > static_cast<int>(Carry::Clay))
        return fail("carrying something unknown");
    if (std::fabs(w.player.x) > valley::kWalkLimit + 1 || std::fabs(w.player.z) > valley::kWalkLimit + 1)
        return fail("the player is outside the valley");
    const int sleep = static_cast<int>(w.sleep);
    if (sleep < 0 || sleep > static_cast<int>(Sleep::Deep)) return fail("an unknown kind of sleep");
    if ((w.sleep == Sleep::Awake) != (w.sleptTick == -1) || w.sleptTick < -1 || w.sleptTick > w.tick) return fail("the sleep's clock is impossible");
    return true;
}

blobsave::SlotFiles slotFiles(const std::string& slot) { return blobsave::slotFiles(slot, "atman.save"); }

}  // namespace

std::vector<uint8_t> encodeSave(const World& w) {
    Writer payload;
    Fields<Writer> fields{payload};
    fields.world(const_cast<World&>(w));  // the Writer only reads
    return blobsave::seal(kFormat, payload.out);
}

bool decodeSave(const std::vector<uint8_t>& bytes, World& out, std::string* error) {
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    // Older formats still load: each later version only added fields.
    const blobsave::Opened file = blobsave::open(kFormat, bytes);
    switch (file.status) {
        case blobsave::Status::Ok: break;
        case blobsave::Status::NotThisFormat: return fail("not an Atman save");
        case blobsave::Status::UnknownVersion:
            return fail("saved by a different version of Atman (format " + std::to_string(file.version) + ")");
        case blobsave::Status::WrongLength: return fail("the save is truncated or has extra bytes");
        case blobsave::Status::Damaged: return fail("the save is damaged (its checksum does not match)");
    }

    Reader r(file.payload, file.size);
    Fields<Reader> fields{r, file.version};
    World w;
    fields.world(w);
    if (!r.done()) return fail("the save's contents do not parse");
    if (!plausible(w, error)) return false;
    out = std::move(w);
    return true;
}

std::string savePath(const std::string& slot) { return slotFiles(slot).current; }
std::string previousSavePath(const std::string& slot) { return slotFiles(slot).previous; }

bool writeSave(const std::string& slot, const World& w, std::string* error) {
    const auto accepts = [](const std::vector<uint8_t>& bytes, std::string* why) {
        World check;
        return decodeSave(bytes, check, why);
    };
    // Never write a save this game could not read back; check what reached the
    // disk before it replaces anything (the new save is flushed to the disk
    // before the rename, Strata's default); keep what was there as the previous
    // save. A damaged save never replaces a good previous one: it is set aside
    // as atman.save.damaged instead (never deleted, in case it can be mended).
    blobsave::WritePolicy policy;
    policy.checkBeforeWrite = true;
    policy.readBack = true;
    policy.keepDamaged = true;
    return blobsave::writeSlot(slotFiles(slot), encodeSave(w), accepts, policy, error);
}

LoadResult loadSave(const std::string& slot, World& out) {
    const blobsave::LoadResult r = blobsave::loadSlot(
        slotFiles(slot), [&out](const std::vector<uint8_t>& bytes, std::string* why) { return decodeSave(bytes, out, why); });
    LoadResult result;
    result.ok = r.ok;
    result.fromPrevious = r.fromPrevious;
    result.message = r.message;
    return result;
}

bool hasSave(const std::string& slot) { return blobsave::hasSlot(slotFiles(slot)); }

std::string defaultSlot() { return blobsave::defaultSlotDir("Atman", "atman"); }

}  // namespace atman
