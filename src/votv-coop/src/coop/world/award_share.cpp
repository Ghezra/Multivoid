// coop/world/award_share.cpp -- see coop/world/award_share.h.

#include "coop/world/award_share.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/net/intent_bucket.h"
#include "coop/net/protocol.h"
#include "coop/net/refusal_tally.h"
#include "coop/net/session.h"
#include "coop/save/save_transfer.h"   // HostSlot: the save the record is kept for

#include "ue_wrap/core/hot_path_guard.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/paths.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_gate.h"
#include "ue_wrap/facts/function_row.h"
#include "ue_wrap/world/awards.h"
#include "ue_wrap/world/economy.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_set>

namespace coop::award_share {
namespace {

namespace N  = coop::net;
namespace R  = ue_wrap::reflection;
namespace sg = ue_wrap::script_gate;
namespace AW = ue_wrap::awards;
namespace fs = std::filesystem;

UE_FACT_FN(kRowAddPoints, "award_share", L"lib_C", L"addPoints", Declared);
constexpr int kTag = 0x41574431;   // 'AWD1'
constexpr int kMaxDepth = 6;       // lib addPoints <- mainGamemode.addPoints <- the award's own function, within this

// HOST: a client's claims. An award completes rarely, a few at once at most (a chain of advancements); the bucket bounds
// what a client that claims on a loop costs the host, and each refusal is counted in the lane's tally.
constexpr N::IntentBudget kBudget{8.0f, 0.5f};
N::IntentBucket g_bucket[N::kMaxPeers];
N::RefusalTally g_refusals{"award_share"};

std::atomic<N::Session*> g_session{nullptr};
bool g_registered = false, g_settled = false;
Counts g_counts;

std::unordered_set<std::wstring> g_paid;   // HOST: "a:<name>" / "v:<name>", lowercase
std::wstring g_loadedSlot;
uint32_t g_loadedSerial = 0;
bool g_loaded = false;

std::wstring Key(AW::Kind kind, const std::wstring& name) {
    std::wstring k = kind == AW::Kind::Achievement ? L"a:" : L"v:";
    for (const wchar_t ch : name) k.push_back(static_cast<wchar_t>(std::towlower(ch)));
    return k;
}

// <mod data>/coop_awards/<slot>.txt, empty for a slot that is not one path component (or none: a New Game not saved yet,
// whose record is kept in memory only).
fs::path RecordPath(const std::wstring& slot) {
    if (slot.empty() || slot == L"." || slot == L".." || slot.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos) return {};
    const std::wstring base = ue_wrap::paths::ModDataDir();
    if (base.empty()) return {};
    return fs::path(base) / L"coop_awards" / (slot + L".txt");
}

void LoadRecord() {
    g_paid.clear();
    g_loadedSlot = coop::save_transfer::HostSlot();
    g_loadedSerial = coop::save_transfer::HostSlotSerial();
    g_loaded = true;
    const fs::path path = RecordPath(g_loadedSlot);
    if (path.empty()) return;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() > 2 && (line[0] == 'a' || line[0] == 'v') && line[1] == ':') g_paid.insert(std::wstring(line.begin(), line.end()));
    }
    UE_LOGI("award_share: HOST %zu award(s) already paid in save '%ls'", g_paid.size(), g_loadedSlot.c_str());
}

void Record(const std::wstring& key) {
    g_paid.insert(key);
    const fs::path path = RecordPath(g_loadedSlot);
    if (path.empty()) return;
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::app);
    out << std::string(key.begin(), key.end()) << '\n';
    if (!out) UE_LOGW("award_share: HOST the record '%ls' could not be written -- this award may pay again after a reload", path.c_str());
}

bool IsHost(N::Session* s) { return s && s->running() && s->role() == N::Role::Host; }
bool IsClient(N::Session* s) { return s && s->running() && s->role() == N::Role::Client; }

// The award a lib_C::addPoints call pays, read off its caller chain: the save_main's progressAchievement or the saveSlot's
// pradvanc frame, and the entry it found there (its local `ind`).
bool AwardOfCall(const sg::Call& c, AW::Kind& kind, std::wstring& name) {
    for (int d = 1; d <= kMaxDepth; ++d) {
        sg::FrameView f;
        if (!sg::FrameAt(c, d, f)) return false;
        const std::wstring fn = R::ToString(R::NameOf(f.function));
        const bool ach = _wcsicmp(fn.c_str(), L"progressAchievement") == 0;
        const bool adv = _wcsicmp(fn.c_str(), L"pradvanc") == 0;
        if (!ach && !adv) continue;
        if (!f.object || !f.locals) return false;
        const int32_t oi = R::FindPropertyOffset(f.function, L"ind");
        if (oi < 0) return false;
        int32_t ind = -1;
        std::memcpy(&ind, f.locals + oi, sizeof(ind));
        kind = ach ? AW::Kind::Achievement : AW::Kind::Advancement;
        return AW::NameAt(kind, f.object, ind, name);
    }
    return false;
}

sg::Verdict OnAddPointsPre(const sg::Call& c) {
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (!IsHost(s) && !IsClient(s)) return sg::Verdict::Run;
    AW::Kind kind{};
    std::wstring name;
    if (!AwardOfCall(c, kind, name)) return sg::Verdict::Run;
    const char* const what = kind == AW::Kind::Achievement ? "achievement" : "advancement";
    if (IsClient(s)) {
        N::AwardClaimPayload p{};
        p.kind = static_cast<uint8_t>(kind);
        const size_t n = name.size() < sizeof(p.name) ? name.size() : sizeof(p.name);
        for (size_t i = 0; i < n; ++i) p.name[i] = static_cast<char>(name[i] < 0x80 ? name[i] : '?');
        p.len = static_cast<uint8_t>(n);
        const bool sent = s->SendReliableToSlot(0, N::ReliableKind::AwardClaim, &p, sizeof(p));
        ++g_counts.claimed;
        UE_LOGI("award_share: CLIENT the %s '%ls' completed -- its points claimed of the host (sent=%d)", what, name.c_str(), sent ? 1 : 0);
        return sg::Verdict::Cancel;
    }
    if (!g_loaded) LoadRecord();
    const std::wstring key = Key(kind, name);
    if (g_paid.count(key)) {
        ++g_counts.duplicates;
        UE_LOGI("award_share: HOST the %s '%ls' was paid in this save already -- not paid again", what, name.c_str());
        return sg::Verdict::Cancel;
    }
    Record(key);
    ++g_counts.paid;
    UE_LOGI("award_share: HOST the %s '%ls' pays into the balance (first in this save)", what, name.c_str());
    return sg::Verdict::Run;
}

}  // namespace

void Install(N::Session* session) {
    g_session.store(session, std::memory_order_release);
    static const bool s_off = coop::config::ResolveFlag(coop::config_registry::rows::award_share_off);
    if (!s_off && !g_registered) g_registered = sg::WatchName(kRowAddPoints, kTag, &OnAddPointsPre, nullptr);
}

void Tick() {
    static const bool s_off = coop::config::ResolveFlag(coop::config_registry::rows::award_share_off);
    N::Session* const s = g_session.load(std::memory_order_acquire);
    if (s_off || !s) return;
    g_refusals.Flush(N::RefusalTally::Clock::now());
    if (IsHost(s) && (!g_loaded || g_loadedSerial != coop::save_transfer::HostSlotSerial())) LoadRecord();
    if (g_settled) return;
    if (!g_registered) {   // taken at Install
        g_settled = true;
        UE_LOGE("award_share: the gate took no watch on lib_C::addPoints -- awards pay on each machine as before");
        return;
    }
    if (!sg::NameWatchSettled(kRowAddPoints, kTag)) return;
    g_settled = true;
    if (sg::NameWatchLive(kRowAddPoints, kTag)) UE_LOGI("award_share: the watch on lib_C::addPoints is live");
    else UE_LOGE("award_share: the watch on lib_C::addPoints settled dead -- awards pay on each machine as before");
}

void OnClaim(N::Session& session, const N::AwardClaimPayload& p, uint8_t senderSlot) {
    UE_ASSERT_GAME_THREAD("award_share::OnClaim");
    if (session.role() != N::Role::Host || senderSlot < 1 || senderSlot >= N::kMaxPeers) return;
    const auto now = N::RefusalTally::Clock::now();
    // The host cannot see a client's progress, so what it checks is the claim itself: a sender in this world, within its
    // budget, naming an award this game has, not paid in this save. An award pays once a save at most, whoever claims it.
    if (!session.IsSlotWorldReady(senderSlot)) {
        g_refusals.Note(senderSlot, "a claim before the sender's world is ready", now);
        return;
    }
    if (!g_bucket[senderSlot].Take(kBudget, ::GetTickCount64())) {
        g_refusals.Note(senderSlot, "a claim past the sender's budget", now);
        return;
    }
    if ((p.kind != static_cast<uint8_t>(AW::Kind::Achievement) && p.kind != static_cast<uint8_t>(AW::Kind::Advancement)) ||
        p.len == 0 || p.len > sizeof(p.name)) {
        g_refusals.Note(senderSlot, "a claim with no award kind or name", now);
        return;
    }
    std::wstring name;
    for (uint8_t i = 0; i < p.len; ++i) {
        const unsigned char ch = static_cast<unsigned char>(p.name[i]);
        if (ch < 0x20 || ch > 0x7E) {
            g_refusals.Note(senderSlot, "a claim whose name is not printable", now);
            return;
        }
        name.push_back(static_cast<wchar_t>(ch));
    }
    const AW::Kind kind = static_cast<AW::Kind>(p.kind);
    const char* const what = kind == AW::Kind::Achievement ? "achievement" : "advancement";
    if (!g_loaded) LoadRecord();
    const std::wstring key = Key(kind, name);
    int32_t award = 0;
    bool completedHere = false;
    if (!AW::AwardOf(kind, name, award, completedHere)) {
        g_refusals.Note(senderSlot, "a claim of an award this game has no entry for", now);
        return;
    }
    // This save completed the advancement on the host's own copy, before any record: its award was paid then.
    if (g_paid.count(key) || (kind == AW::Kind::Advancement && completedHere)) {
        ++g_counts.duplicates;
        UE_LOGI("award_share: HOST slot %u's %s '%ls' was paid in this save already -- not paid again", static_cast<unsigned>(senderSlot),
                what, name.c_str());
        return;
    }
    Record(key);
    if (award <= 0) return;
    ++g_counts.paid;
    const bool ok = ue_wrap::economy::AddPoints(award);
    UE_LOGI("award_share: HOST slot %u's %s '%ls' pays %d into the balance (first in this save, ok=%d)", static_cast<unsigned>(senderSlot),
            what, name.c_str(), award, ok ? 1 : 0);
}

void OnDisconnect() {
    if (g_counts.paid || g_counts.duplicates || g_counts.claimed)
        UE_LOGI("award_share: session end -- paid %u, duplicates not paid %u, claimed %u", g_counts.paid, g_counts.duplicates, g_counts.claimed);
    g_counts = Counts{};
    for (N::IntentBucket& b : g_bucket) b.Reset();
    g_refusals.Clear();
    g_loaded = false;
    g_paid.clear();
}

Counts Read() { return g_counts; }

}  // namespace coop::award_share
