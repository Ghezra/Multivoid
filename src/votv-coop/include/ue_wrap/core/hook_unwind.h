// ue_wrap/core/hook_unwind.h -- a stolen call returns into its own function, not the trampoline.
//
// MinHook copies a hooked function's first instructions into its trampoline. When one of them is
// a call, the callee returns into MinHook's memory, which has no unwind data: an exception raised
// under that call cannot unwind past it, no handler above it runs, and the process dies with no
// crash report (Wine and Proton log "unable to dispatch exception", issue 415). The copied call is
// always the last instruction MinHook copies, so it can return straight to the instruction after
// it in the function itself: push that address, then jump to the callee. The function's own unwind
// data then covers the frame, and the function goes on exactly as the trampoline's jump back would.
#pragma once

namespace ue_wrap::hook_unwind {

enum class Result { None, Rewritten, Unknown };

// Rewrites `trampoline` when the bytes MinHook stole from `target` end in a call. Run it between
// MH_CreateHook and the enable, while nothing executes the trampoline. Unknown: a call was stolen
// but MinHook's copy did not look as expected, and it was left alone.
Result ReturnCallHome(void* target, void* trampoline);

// With VOTVCOOP_CALL_HOME_DRILL=1: hooks a probe whose stolen bytes end in a call and walks the
// stack from inside the callee: the call-home drill line says PASS when the walk reaches the
// probe's caller and FAIL when it stops at the trampoline. Red: VOTVCOOP_CALL_HOME_OFF=1 leaves
// every trampoline as MinHook built it, so the drill must FAIL.
void RunDrill();

}  // namespace ue_wrap::hook_unwind
