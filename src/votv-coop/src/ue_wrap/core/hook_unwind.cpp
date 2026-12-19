#include "ue_wrap/core/hook_unwind.h"

#include "ue_wrap/core/hook.h"
#include "ue_wrap/core/log.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "hde64.h"

extern "C" {
void hook_unwind_probe();
void (*hook_unwind_probe_callee)() = nullptr;
}

namespace ue_wrap::hook_unwind {
namespace {

constexpr int kSlot = 64;    // MinHook's trampoline slot
constexpr int kJmpAbs = 14;  // FF 25 00000000, then the address
constexpr int kCallAbs = 16; // MinHook's copy of a relative call: FF 15 02000000, EB 08, the address
constexpr int kHead = 13;    // push imm32; mov dword [rsp+4], imm32

bool EnvOn(const char* name) {
    char v[8]{};
    return ::GetEnvironmentVariableA(name, v, sizeof(v)) > 0 && v[0] == '1';
}

// Where in the slot the trampoline's jump back to `home` starts, or -1.
int BackJump(const uint8_t* tr, uintptr_t home) {
    for (int off = 0; off + kJmpAbs <= kSlot; ++off) {
        if (tr[off] != 0xFF || tr[off + 1] != 0x25 || tr[off + 2] || tr[off + 3] || tr[off + 4] || tr[off + 5]) continue;
        uint64_t to = 0;
        std::memcpy(&to, tr + off + 6, sizeof(to));
        if (to == home) return off;
    }
    return -1;
}

// The jump that replaces MinHook's copy of the call at `c`, built in `jmp`; its length, or 0.
int BuildJump(const uint8_t* c, const hde64s& hs, uint8_t* jmp) {
    if (hs.opcode == 0xE8) {
        static const uint8_t kSig[8] = {0xFF, 0x15, 0x02, 0x00, 0x00, 0x00, 0xEB, 0x08};
        if (std::memcmp(c, kSig, sizeof(kSig)) != 0) return 0;
        std::memset(jmp, 0, kJmpAbs);
        jmp[0] = 0xFF; jmp[1] = 0x25;  // jmp [rip+0], then the callee
        std::memcpy(jmp + 6, c + 8, 8);
        return kJmpAbs;
    }
    // call r/m64 is copied as it stands (a RIP-relative one re-aimed); ModR/M reg 2 becomes 4.
    const int extra = ((hs.flags & F_SIB) ? 1 : 0) + ((hs.flags & F_DISP8) ? 1 : 0) + ((hs.flags & F_DISP32) ? 4 : 0);
    const int modrmAt = static_cast<int>(hs.len) - 1 - extra;
    if (modrmAt < 1 || (c[modrmAt] & 0x38) != 0x10) return 0;
    std::memcpy(jmp, c, hs.len);
    jmp[modrmAt] = static_cast<uint8_t>((jmp[modrmAt] & ~0x38) | 0x20);
    return static_cast<int>(hs.len);
}

}  // namespace

Result ReturnCallHome(void* target, void* trampoline) {
    static const bool s_off = EnvOn("VOTVCOOP_CALL_HOME_OFF");  // red
    if (s_off || !target || !trampoline) return Result::None;
    const auto* t = static_cast<const uint8_t*>(target);
    auto* tr = static_cast<uint8_t*>(trampoline);
    // Walk the stolen instructions as MinHook does: until the 5-byte jump fits.
    int pos = 0;
    hde64s hs{};
    while (pos < 5) {
        const unsigned len = hde64_disasm(t + pos, &hs);
        if (hs.flags & F_ERROR) return Result::None;
        pos += static_cast<int>(len);
    }
    const bool rel = hs.opcode == 0xE8;
    if (!rel && !(hs.opcode == 0xFF && hs.modrm_reg == 2)) return Result::None;
    const uintptr_t home = reinterpret_cast<uintptr_t>(t + pos);
    const int back = BackJump(tr, home);
    const int callLen = rel ? kCallAbs : static_cast<int>(hs.len);
    if (back < callLen) return Result::Unknown;
    uint8_t* const c = tr + back - callLen;
    uint8_t out[kHead + kJmpAbs]{};
    const int jmpLen = BuildJump(c, hs, out + kHead);
    const int room = callLen + kJmpAbs;
    if (!jmpLen || kHead + jmpLen > room) return Result::Unknown;
    if (!rel && (hs.modrm & 0xC7) == 0x05) {  // a RIP-relative operand moves: keep its slot
        int32_t disp = 0;
        std::memcpy(&disp, c + hs.len - 4, 4);
        const intptr_t slot = reinterpret_cast<intptr_t>(c) + hs.len + disp;
        const intptr_t nd = slot - (reinterpret_cast<intptr_t>(c) + kHead + jmpLen);
        const auto d32 = static_cast<int32_t>(nd);
        if (d32 != nd) return Result::Unknown;
        std::memcpy(out + kHead + jmpLen - 4, &d32, 4);
    }
    const uint32_t lo = static_cast<uint32_t>(home), hi = static_cast<uint32_t>(home >> 32);
    out[0] = 0x68; std::memcpy(out + 1, &lo, 4);                                  // push home (low half)
    out[5] = 0xC7; out[6] = 0x44; out[7] = 0x24; out[8] = 0x04; std::memcpy(out + 9, &hi, 4);  // its high half
    DWORD old = 0;
    if (!::VirtualProtect(c, room, PAGE_EXECUTE_READWRITE, &old)) return Result::Unknown;
    std::memcpy(c, out, kHead + jmpLen);
    std::memset(c + kHead + jmpLen, 0xCC, room - kHead - jmpLen);
    DWORD tmp = 0;
    ::VirtualProtect(c, room, old, &tmp);
    ::FlushInstructionCache(::GetCurrentProcess(), c, room);
    return Result::Rewritten;
}

namespace {

void (*g_probeTrampoline)() = nullptr;
bool g_reached = false;
DWORD64 g_callerBegin = 0, g_callerEnd = 0;

void ProbeDetour() { g_probeTrampoline(); }

// The callee under the stolen call: does the stack walk from here reach the probe's caller?
void ProbeCallee() {
    void* frames[24]{};
    const USHORT n = ::RtlCaptureStackBackTrace(0, 24, frames, nullptr);
    for (USHORT i = 0; i < n; ++i) {
        const auto a = reinterpret_cast<DWORD64>(frames[i]);
        if (a >= g_callerBegin && a < g_callerEnd) g_reached = true;
    }
}

volatile int g_after = 0;

// Not a tail call: the probe returns here, so this frame (and its unwind entry) is on the stack.
__declspec(noinline) void CallProbe() {
    hook_unwind_probe();
    g_after = g_after + 1;
}

}  // namespace

void RunDrill() {
    if (!EnvOn("VOTVCOOP_CALL_HOME_DRILL")) return;
    DWORD64 base = 0;
    const auto* fn = ::RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(&CallProbe), &base, nullptr);
    if (!fn) { UE_LOGE("hook: call-home drill INVALID (no unwind entry for its caller)"); return; }
    g_callerBegin = base + fn->BeginAddress;
    g_callerEnd = base + fn->EndAddress;
    hook_unwind_probe_callee = &ProbeCallee;
    if (!hook::Install(reinterpret_cast<void*>(&hook_unwind_probe), reinterpret_cast<void*>(&ProbeDetour),
                       reinterpret_cast<void**>(&g_probeTrampoline))) {
        UE_LOGE("hook: call-home drill INVALID (the probe would not hook)");
        return;
    }
    CallProbe();
    UE_LOGI("hook: call-home drill %s (the stack walk from under the stolen call %s the probe's caller)",
            g_reached ? "PASS" : "FAIL", g_reached ? "reaches" : "stops short of");
}

}  // namespace ue_wrap::hook_unwind
