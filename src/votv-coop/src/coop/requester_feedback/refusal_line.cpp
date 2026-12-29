// coop/requester_feedback/refusal_line.cpp -- see coop/requester_feedback/refusal_line.h.

#include "coop/requester_feedback/refusal_line.h"

#include "coop/net/net_clock.h"
#include "coop/net/protocol.h"
#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/player/roster_ledger.h"
#include "coop/requester_feedback/requester_feedback.h"
#include "coop/text/utf8_codec.h"

#include "ue_wrap/world/votv_lib.h"

#include <cstring>
#include <string>

namespace coop::refusal_line {
namespace {
constexpr uint64_t kTellEveryMs = 5000;
coop::roster_ledger::PerSlotState<uint64_t> g_toldAt;
}  // namespace

void Tell(coop::net::Session& session, uint8_t slot, const char* line) {
    namespace RF = coop::requester_feedback;
    if (!line || slot == 0 || slot >= coop::net::kMaxPeers) return;
    const uint64_t now = coop::net::NowMs();
    if (g_toldAt[slot] && now - g_toldAt[slot] < kTellEveryMs) return;
    if (RF::Refused() || !RF::Ready() || !session.IsSlotWorldReady(slot)) return;
    void* const local = coop::players::Registry::Get().Local();
    std::wstring text;
    if (!local || !coop::text::FromUtf8Strict(line, std::strlen(line), &text)) return;
    g_toldAt[slot] = now;
    {
        RF::Scope feedback(slot, 0);
        if (RF::CurrentSlot() == slot) ue_wrap::votv_lib::AddHint(text, 0, local);
    }
    RF::Deny(session, slot);
}

}  // namespace coop::refusal_line
