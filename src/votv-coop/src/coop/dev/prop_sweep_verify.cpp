// coop/dev/prop_sweep_verify.cpp -- see coop/dev/prop_sweep_verify.h.

#include "coop/dev/prop_sweep_verify.h"

#include "coop/config/config.h"
#include "coop/dev/drill_chat.h"
#include "coop/element/registry.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/puppet_drive.h"
#include "coop/player/remote_player.h"
#include "coop/props/prop_wire_parity.h"
#include "coop/props/prop_key_index.h"
#include "coop/props/remote_prop.h"
#include "drive_drill_verbs.h"
#include "ue_wrap/actors/item_spawn.h"
#include "ue_wrap/actors/prop.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/engine/engine.h"

#include <windows.h>

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace coop::dev::prop_sweep_verify {
namespace {

namespace R = ue_wrap::reflection;
namespace E = ue_wrap::engine;
namespace chat = coop::dev::drill_chat;

// The host's own last group line: a peer's chat lane does not hand back its own lines.
std::string g_hostLine;

constexpr uint64_t kStartMs = 50000;     // the session's clock before the first group
constexpr uint64_t kReadMs = 10000;      // a group's copies are read this long after its line
constexpr uint64_t kThrowMs = 12000;     // slot 1 takes the turn class this long after the line
constexpr uint64_t kRestMs = 24000;      // and every peer reads it again at this
constexpr uint64_t kGroupMs = 28000;     // the host destroys the group and starts the next
constexpr float kGridCm = 120.f;
constexpr int kRow = 5;

size_t EnvSize(const char* name, size_t fallback) {
    const std::string v = coop::config::ReadEnv(name);
    return v.empty() ? fallback : static_cast<size_t>(std::strtoull(v.c_str(), nullptr, 10));
}

const std::string& FilePath() {
    static const std::string v = coop::config::ReadEnv("VOTVCOOP_PROP_VERIFY");
    return v;
}

std::vector<std::wstring> LoadClasses() {
    std::vector<std::wstring> out;
    std::ifstream in(FilePath());
    std::string l;
    while (std::getline(in, l)) {
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        if (l.empty() || l[0] == '#' || l[0] == '*') continue;
        out.emplace_back(l.begin(), l.end());
    }
    const size_t first = (std::min)(out.size(), EnvSize("VOTVCOOP_PROP_VERIFY_FIRST", 0));
    const size_t count = EnvSize("VOTVCOOP_PROP_VERIFY_COUNT", out.size());
    return std::vector<std::wstring>(out.begin() + static_cast<std::ptrdiff_t>(first),
                                     out.begin() + static_cast<std::ptrdiff_t>((std::min)(out.size(), first + count)));
}

// A throw spawns the item anew under its key and a new element id: the rest is found by the key.
void LogCopy(const char* who, int group, const char* what, uint32_t eid, const std::wstring& key = L"") {
    void* a = coop::remote_prop::ResolveLiveActorByEid(eid);
    if (!a && !key.empty()) a = coop::prop_key_index::Find(key);
    ue_wrap::FVector at{};
    if (!a || !E::TryGetActorLocation(a, at)) {
        UE_LOGI("[PVERIFY] %s g%d %s eid=%u missing", who, group, what, eid);
        return;
    }
    UE_LOGI("[PVERIFY] %s g%d %s eid=%u cls=%ls at %.1f %.1f %.1f flags=0x%02x", who, group, what, eid,
            R::ClassNameOf(a).c_str(), at.X, at.Y, at.Z, static_cast<unsigned>(coop::prop_wire_parity::PhysFlagsOf(a)));
}

// Every peer: the group lines seen, and when each was seen.
struct Seen {
    int group = -1;
    uint64_t at = 0;
    std::vector<uint32_t> eids;
    bool read = false, thrownTaken = false, thrown = false, rest = false;
    std::wstring turnKey;   // the turn class's key, read with the copies
};

}  // namespace

void Tick(coop::net::Session* session) {
    // VOTVCOOP_PROP_VERIFY_SOLO=1: the host sweeps with nobody in, by its own player, to tell a class's own cost from
    // its sync's.
    static const bool s_solo = coop::config::ReadEnv("VOTVCOOP_PROP_VERIFY_SOLO") == "1";
    if (FilePath().empty() || !session || (!s_solo && !session->connected())) return;
    auto& reg = coop::players::Registry::Get();
    void* const me = reg.Local();
    if (!me) return;
    const bool host = session->role() == coop::net::Role::Host;
    const int slot = host ? 0 : reg.LocalPeerId();
    const char* const who = host ? "host" : (slot == 1 ? "c1" : (slot == 2 ? "c2" : "cN"));
    const uint64_t now = ::GetTickCount64();
    static const uint64_t s_t0 = now;

    if (host) [&] {
        static std::vector<std::wstring> s_classes;
        static bool s_loaded = false;
        static size_t s_next = 0;
        static int s_group = -1;
        static uint64_t s_groupAt = 0;
        static std::vector<void*> s_actors;
        static std::vector<std::wstring> s_names;   // the group's classes, in spawn order, for the line
        static bool s_named = true;
        static uint64_t s_namedAt = 0;   // the group's clock: a spawn can hitch past a whole group's time
        if (!s_loaded) {
            s_loaded = true;
            s_classes = LoadClasses();
            UE_LOGI("[PVERIFY] host: %zu classes to verify", s_classes.size());
        }
        if (now - s_t0 < kStartMs || (!s_solo && (!session->IsSlotWorldReady(1) || !session->IsSlotWorldReady(2)))) return;
        // A spawn's element id is minted a tick or two later (the spawn watcher's drain): the line goes 3 s on.
        if (!s_named && now - s_groupAt >= 3000) {
            s_named = true;
            std::string line = "pverify g" + std::to_string(s_group);
            for (size_t i = 0; i < s_actors.size(); ++i) {
                void* const a = s_actors[i];
                const coop::element::ElementId e =
                    a && R::IsLive(a) ? coop::element::Registry::Get().EidForActor(a) : coop::element::kInvalidId;
                const uint32_t eid = e == coop::element::kInvalidId ? 0u : static_cast<uint32_t>(e);
                line += " " + std::to_string(eid);
                UE_LOGI("[PVERIFY] host g%d spawn %ls %s eid=%u", s_group, s_names[i].c_str(),
                        !a ? "FAILED" : (R::IsLive(a) ? "ok" : "ok-then-gone"), eid);
            }
            chat::Say(line);
            g_hostLine = line;
            s_namedAt = now;
        }
        if (s_group >= 0 && (!s_named || now - s_namedAt < kGroupMs)) return;
        for (void* a : s_actors)
            if (a && R::IsLive(a)) E::DestroyActor(a);
        s_actors.clear();
        s_names.clear();
        if (s_next >= s_classes.size()) {
            static bool s_done = false;
            if (!s_done) {
                s_done = true;
                UE_LOGI("[PVERIFY] host done: %d groups", s_group + 1);
                UE_LOGI("[ENTITY] done");
            }
            return;
        }
        void* const p1 = s_solo ? me : coop::puppet_drive::Puppet(1).GetActor();
        ue_wrap::FVector o{};
        if (!p1 || !E::TryGetActorLocation(p1, o)) return;
        const ue_wrap::FVector f = E::GetActorForwardVector(p1);
        const size_t groupSize = (std::max<size_t>)(1, EnvSize("VOTVCOOP_PROP_VERIFY_GROUP", 20));
        const size_t end = (std::min)(s_classes.size(), s_next + groupSize);
        ++s_group;
        for (size_t i = s_next; i < end; ++i) {
            const int k = static_cast<int>(i - s_next);
            const float ahead = 200.f + kGridCm * static_cast<float>(k / kRow), side = kGridCm * static_cast<float>(k % kRow - kRow / 2);
            const ue_wrap::FVector at{o.X + f.X * ahead - f.Y * side, o.Y + f.Y * ahead + f.X * side, o.Z + 60.f};
            s_actors.push_back(ue_wrap::item_spawn::Spawn(s_classes[i].c_str(), at));
            s_names.push_back(s_classes[i]);
        }
        s_next = end;
        s_groupAt = now;
        s_named = false;
    }();

    // Every peer: the newest group line, read at kReadMs and the turn class's rest at kRestMs.
    static Seen s;
    for (int g = s.group + 1; g < s.group + 3; ++g) {
        std::string rest;
        const std::string prefix = "pverify g" + std::to_string(g) + " ";
        if (host && g_hostLine.rfind(prefix, 0) == 0) rest = g_hostLine.substr(prefix.size());
        else if (!chat::SeenRestOf(prefix, &rest)) continue;
        s = Seen{};
        s.group = g;
        s.at = now;
        std::istringstream in(rest);
        uint32_t e = 0;
        while (in >> e) s.eids.push_back(e);
    }
    if (s.group < 0 || s.eids.empty()) return;
    const uint32_t turn = s.eids[static_cast<size_t>(s.group) % s.eids.size()];
    if (!s.read && now - s.at >= kReadMs) {
        s.read = true;
        for (uint32_t e : s.eids)
            if (e) LogCopy(who, s.group, "copy", e);
        if (void* const ta = turn ? coop::remote_prop::ResolveLiveActorByEid(turn) : nullptr)
            s.turnKey = ue_wrap::prop::GetInteractableKeyString(ta);
    }
    if (slot == 1 && !s.thrownTaken && now - s.at >= kThrowMs) {
        s.thrownTaken = true;
        void* const a = turn ? coop::remote_prop::ResolveLiveActorByEid(turn) : nullptr;
        const bool held = a && coop::dev::drive_drill_verbs::Hold(me, a);
        UE_LOGI("[PVERIFY] c1 g%d turn eid=%u asked into the hand (%d)", s.group, turn, held ? 1 : 0);
    }
    if (slot == 1 && s.thrownTaken && !s.thrown && now - s.at >= kThrowMs + 2000) {
        s.thrown = true;
        UE_LOGI("[PVERIFY] c1 g%d turn eid=%u thrown (%d)", s.group, turn, coop::dev::drive_drill_verbs::Throw(me) ? 1 : 0);
    }
    if (!s.rest && now - s.at >= kRestMs) {
        s.rest = true;
        if (turn) LogCopy(who, s.group, "rest", turn, s.turnKey);
    }
}

}  // namespace coop::dev::prop_sweep_verify
