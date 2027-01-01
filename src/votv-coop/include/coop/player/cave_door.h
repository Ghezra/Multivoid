#pragma once
#include "coop/net/session.h"
#include "ue_wrap/core/types.h"

namespace coop::cave_door {
bool Install(net::Session& session);
bool Consume(void* door);
bool Allowed(net::Session& session, uint8_t slot, const ue_wrap::FVector& home);
void Refused();
void Clear();
}  // namespace coop::cave_door
