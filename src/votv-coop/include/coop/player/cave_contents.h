#pragma once
#include "coop/net/session.h"
#include <cstddef>

namespace coop::cave_contents {
bool Install();
void Born(void* actor);
void Ready();
void Tick();
void Reset();
size_t Size();
bool Send(net::Session& session, uint8_t slot, size_t index);
bool Apply(const net::Session::ReliableMessage& msg);
bool Healthy();
bool Resend(net::Session& session, uint8_t slot, uint32_t eid, size_t cursor);
void BindBirth(const net::PropSpawnPayload& birth, const char* rejected = nullptr);
void Unavailable(uint32_t eid);
bool Waiting();
uint32_t PendingBirth();
void CancelBirth(uint32_t eid);
void Retried(const net::PropSpawnPayload& birth);
bool Sent(void* actor, size_t cursor);
size_t Meshes();
size_t Props();
void Forget(void* actor);
void Left();
size_t CountClass(const wchar_t* name);
namespace dev {
using BirthFilter = bool (*)(net::PropSpawnPayload&);
void SetBirthFilter(BirthFilter filter);
bool Deliver(net::PropSpawnPayload& birth);
void* Lamp(size_t index);
}  // namespace dev
}  // namespace coop::cave_contents
