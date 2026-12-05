// coop/dev/prop_act_port_drill_detail.h -- IMPLEMENTATION-PRIVATE (src tree, not include/): what the ported families' drill files
// share. prop_act_port_drill.cpp holds the arm, its steps, the words, the verdict and the tick; _host.cpp the host's props, seeds
// and judgement; _peers.cpp the asker's presses and the witness's copies. Game thread only.

#pragma once

#include "coop/session/rig_verdict.h"

#include <cstddef>
#include <cstdint>

namespace coop::net { class Session; }

namespace coop::dev::prop_act_port_drill::detail {

enum class Arm : uint8_t { Off, Curio, Critter, Stock, Consume, Gadget, Touch, Shot, Self, Forged, Tell, Gate, Join, Kitchen, Grill };
enum class Who : uint8_t { Host, Asker, Witness };

inline constexpr uint8_t kAskerSlot = 1, kWitnessSlot = 2;

// How the asker presses a step's prop: the game's own action menu (`action`), a function of its copy with no argument (`fn`), a
// tripod's turn (its angles stepped and setAngle run), a cookinator's shot of the prop (a cookinator of the asker's own, `fn` its
// class, fired with its hit on the prop), the car keys (the gamemode's car's alarm), or the hand's food eaten (`fn` its `eaten`).
enum class Press : uint8_t { Action, Call, Turn, Fired, CarKeys, HandEat };

struct Step {
    const char* what;
    const wchar_t* cls;     // the class the host spawns; null for a step on no prop of the drill's (the car keys, a hand's food)
    uint8_t family;         // the PropActFamily byte the press asks
    bool commit;            // the host's event is the asker's commit (Apply::AtCommit), else its own run (Apply::HostRun)
    Press press;
    uint8_t action;
    const wchar_t* fn;      // Call: the function; Action: a bool of the asker's copy set before the press (null: none)
    const wchar_t* hold;    // a row taken into the hand before the press (null: none), and its class
    const wchar_t* holdCls;
    bool state;             // the witness's copy is judged against the host's state after the step
};

// The arm's steps, in the order the asker walks them; at most kMaxSteps.
inline constexpr size_t kMaxSteps = 6;
const Step* Steps(size_t& n);

// The words of the DevDrillMarker lane (tag kPropActPort). The host's first words are the steps' element ids, one a step (0 for a
// step on no prop), then kInit and each step's state before its press (a step of no state reads 0, 0). A control word is below
// kControlMax, its step in the low byte; a data word has the high bit: kData | step << 24 | flags << 16 | value & 0xFFFF.
inline constexpr uint32_t kGranted = 0x100;    // asker to host: the step's ask was answered granted (or its commit sent)
inline constexpr uint32_t kRefused = 0x200;    // asker to host: the step's ask was answered refused
inline constexpr uint32_t kNotAsked = 0x300;   // asker to host: the press sent no ask (its copy ran it alone)
inline constexpr uint32_t kTook = 0x400;       // witness to host: its copy took the step's state
inline constexpr uint32_t kHeld = 0x500;       // asker to host (gate): its copy did not move under the host-only body
inline constexpr uint32_t kMoved = 0x600;      // asker to host (gate): its copy moved under it
inline constexpr uint32_t kJudge = 0x700;      // host to joiner (join): the data words that follow are the snapshot to find
inline constexpr uint32_t kEnded = 0x800;      // either peer: the arm (its batch index in the low byte) said its verdict
inline constexpr uint32_t kArmReady = 0xA00;   // client to host (a batch): it moved on to the arm of the low byte
inline constexpr uint32_t kArmStart = 0xB00;   // host to all (a batch): the arm of the low byte starts; words before it are stale
inline constexpr uint32_t kInit = 0x900;       // host to all: the data words that follow are each step's state before its press
inline constexpr uint32_t kControlMax = 0x1000;
inline constexpr uint32_t kData = 0x80000000u;

inline constexpr float kWalkReachCm = 150.f;
inline constexpr int kWalkDeadlineS = 120;
inline constexpr uint64_t kBoundMs = 90000;    // every wait that ends on no event says INVALID after this
inline constexpr uint64_t kNameBoundMs = 300000;   // a client's wait for the steps' names: the host waits for the second client
inline constexpr uint64_t kArmLimitMs = 200000;    // HOST: an arm of a batch that runs past this says INVALID and the next starts

constexpr uint32_t Data(uint32_t step, uint8_t flags, int32_t value) {
    return kData | ((step & 0x7Fu) << 24) | (static_cast<uint32_t>(flags) << 16) | (static_cast<uint32_t>(value) & 0xFFFFu);
}
constexpr bool IsData(uint32_t w) { return (w & kData) != 0; }
constexpr uint32_t StepOf(uint32_t w) { return IsData(w) ? (w >> 24) & 0x7Fu : w & 0xFFu; }
constexpr uint32_t ControlOf(uint32_t w) { return w & 0xFF00u; }
constexpr uint8_t FlagsOf(uint32_t w) { return static_cast<uint8_t>((w >> 16) & 0xFFu); }
constexpr int32_t ValueOf(uint32_t w) { return static_cast<int32_t>(w & 0xFFFFu); }

// ---- prop_act_port_drill.cpp ----
Arm CurrentArm();
size_t ArmIndex();   // the arm's place in the batch (VOTVCOOP_PROP_ACT_PORT_DRILL's comma list), 0 for one arm
Who WhoAmI();
uint64_t Now();
void Fact(const char* fmt, ...);
void Finish(coop::rig_verdict::Outcome outcome, const char* fmt, ...);   // said once; the other peers told; a bound says Invalid only
bool Ended();
bool NextWord(uint32_t& word);
void SendWord(coop::net::Session& s, uint32_t word);
void SendWordTo(coop::net::Session& s, int slot, uint32_t word);
uint32_t EidOf(void* prop);
// A state family's prop's state, as the drill compares it: the family's six bytes' flags and value (a prop_act_kit state), or a
// state of another shape's first byte as its flags. False for a prop of no state family.
bool ReadState(void* prop, uint8_t& flags, int32_t& value);
// HOST: the prop's family writes the flags and value onto the host's copy (its kind byte kept) and tells every client.
bool SeedState(void* prop, uint8_t flags, int32_t value);
// A bool property of `o` by name set (its byte and mask): what the press stands on that no state carries (a cord's power, the
// knob looked at). False when the class has none.
bool SetBoolField(void* o, const wchar_t* name, bool v);

// ---- prop_act_port_drill_host.cpp ----
void HostTick(coop::net::Session& s);
void HostReset();
void HostArmReset();   // a batch's next arm: the host's steps start over from its peers
// ---- prop_act_port_drill_peers.cpp ----
void PeerTick(coop::net::Session& s, Who who);
void PeerReset();
void PeerArmReset();   // a batch's next arm: a client's steps start over

}  // namespace coop::dev::prop_act_port_drill::detail
