// coop/content_policy/host_list.cpp -- see coop/content_policy/host_list.h.

#include "coop/content_policy/host_list.h"

#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/slot_mask.h"
#include "ue_wrap/core/log.h"

#include <cstdint>

namespace coop::content_policy::host_list {
namespace {

AllAnnouncedFn g_all[kKindCount] = {};
coop::players::SlotMask g_owed;   // the slots still to be told

bool AllKindsAnnounced() {
    for (const AllAnnouncedFn all : g_all)
        if (all && !all()) return false;
    return true;
}

}  // namespace

void Register(Kind kind, AllAnnouncedFn allAnnounced) { g_all[static_cast<size_t>(kind)] = allAnnounced; }

void Owe(int slot) {
    if (slot > 0 && slot < static_cast<int>(coop::players::kMaxPeers)) g_owed.Set(slot);
}

bool Owes(int slot) {
    return slot > 0 && slot < static_cast<int>(coop::players::kMaxPeers) && g_owed.Has(slot);
}

void Tick(coop::net::Session& session) {
    if (g_owed.None() || !AllKindsAnnounced()) return;
    for (int slot = 1; slot < static_cast<int>(coop::players::kMaxPeers); ++slot) {
        if (!g_owed.Has(slot)) continue;
        if (!session.SendReliableToSlot(slot, coop::net::ReliableKind::ContentListEnd, nullptr, 0)) continue;
        g_owed.Clear(slot);
        UE_LOGI("content_policy: slot %d told that every file this host offers is announced", slot);
    }
}

void OnPeerLeft(int slot) {
    if (slot > 0 && slot < static_cast<int>(coop::players::kMaxPeers)) g_owed.Clear(slot);
}

void OnDisconnect() { g_owed.ClearAll(); }

}  // namespace coop::content_policy::host_list
