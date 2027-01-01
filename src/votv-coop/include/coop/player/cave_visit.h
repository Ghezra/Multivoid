#pragma once

#include "coop/net/session.h"
#include "ue_wrap/core/types.h"

namespace coop::cave_visit {

enum class Admission { Idle, Waiting, Place, In, Refused };
void Install(net::Session& session);
void StopAmbience();
bool Together(int slot);
int NextVisitor(ue_wrap::FVector& eye);
void Sleep(int slot);
bool Request(net::Session& session);
void Receive(net::Session& session, const net::Session::ReliableMessage& msg);
void Tick(net::Session& session);
void Leave(net::Session& session);
void Disconnect(int slot);
void Reset();
ue_wrap::FVector Arrival();
Admission Local();
bool CanPlace(void* me);
bool MoveHome(void* me, const ue_wrap::FVector& where);
bool MoveInside(void* me, const ue_wrap::FVector& where);
void Placed();
bool Receiving();
bool RequestBirth(uint32_t eid);
bool HasBirth(int slot, void* actor);
bool Inside(int slot);

}  // namespace coop::cave_visit
