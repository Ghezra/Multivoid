// coop/dev/vacuum_drill_detail.h -- IMPLEMENTATION-PRIVATE (src tree, not include/): what the vacuum drill's files share.
// vacuum_drill.cpp holds the row, the tick and what a peer reads and does with its vacuum; _host.cpp the host's script and
// the verdict, and the host alone; _guest.cpp the two guests. The peers talk over lobby-chat lines. Game thread only.

#pragma once

#include "ue_wrap/core/types.h"

#include <cstdint>
#include <string>

namespace coop::net { class Session; }

namespace coop::dev::vacuum_drill::detail {

constexpr const char* kHead = "[VACUUM-DRILL] ";
constexpr const wchar_t* kThingClass = L"prop_screwdriver_C";
constexpr uint64_t kBoundMs = 90000;       // a step's bound; past it, INVALID
constexpr uint64_t kJoinBoundMs = 280000;  // the bound of the two guests' joins

enum class Arm : uint8_t { Off, Run, Alone };
Arm TheArm();

uint64_t NowMs();
void Say(const std::string& word);                        // one chat line to the other peers, the drill's head in front
bool Heard(const char* word);                             // a peer's line holding it has been seen
bool HeardRest(const char* word, std::string* rest);      // and what follows it

void* Thing(uint32_t eid);       // the live prop of an element id, or null
float Dist(const ue_wrap::FVector& a, const ue_wrap::FVector& b);
int Records();                   // screwdriver records in the local player's inventory, -1 when unread
// A screwdriver 1.5 m before `body`, a little above its feet, so the pull is not mostly downward. Host only.
void* SpawnBefore(void* body);

bool TakeVacuum();               // the vacuum into the local hand; false until it can be
bool VacuumInHand();
void EmptyHand();
// The view on `thing` while it is farther than 60 cm from the eye (nearer, the direction to it swings wildly). Its distance
// from the eye, -1 when unread.
float AimAt(void* me, void* thing);
bool Use(void* me, const wchar_t* fn);   // the vacuum's own right use, pressed or let go, as the player's hand calls it

void HostTick(coop::net::Session& s);
void AloneTick();
void HostReset();
void GuestTick();
void GuestReset();

}  // namespace coop::dev::vacuum_drill::detail
