// coop/building/roll_act_detail.h -- IMPLEMENTATION-PRIVATE (src tree, not include/): what roll_act.cpp takes from
// roll_ask.cpp, the guest's PREs its watches name and the answers its families hear. Game thread.

#pragma once

#include "coop/building/roll_ask.h"
#include "coop/props/prop_act_families.h"
#include "ue_wrap/core/script_gate.h"

namespace coop::roll_act::detail {

// The guest's PREs: a roll's action 4, a roll used from the hand, a rug roll's lay on the ground, a laid piece's action.
ue_wrap::script_gate::Verdict OnRollActionPre(const ue_wrap::script_gate::Call& call);
ue_wrap::script_gate::Verdict OnHandUsePre(const ue_wrap::script_gate::Call& call);
ue_wrap::script_gate::Verdict OnPlaceGroundPre(const ue_wrap::script_gate::Call& call);
ue_wrap::script_gate::Verdict OnPieceActionPre(const ue_wrap::script_gate::Call& call);
// The host's answer to a Roll ask of this guest's (Family::onReply).
void OnRollReply(uint32_t eid, const coop::prop_act_families::Verb& verb, bool granted);
// The session ended: the lay under way goes.
void ForgetLay();

// Whether `obj` is of the class named `cls` or of one below it.
bool IsA(void* obj, const wchar_t* cls);
// The counts dev::Read copies; the host's half writes its own of them.
dev::Counts& Counted();

}  // namespace coop::roll_act::detail
