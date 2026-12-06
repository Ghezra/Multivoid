// coop/props/bucket_sync_internal.h -- IMPLEMENTATION-PRIVATE (src tree, not include/): the bucket_sync helpers the fork's
// fill ask (bucket_fill_ask.cpp) shares, defined in bucket_sync.cpp's internal namespace. Game thread.

#pragma once

#include "coop/net/protocol.h"
#include "coop/net/session.h"

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace coop::bucket_sync {
namespace internal {

extern std::atomic<coop::net::Session*> g_session;
uint64_t Now();
bool Skipped(void* actor);
bool ReadRow(void* actor, uint32_t eid, coop::net::BucketRow& r);
bool RowInRange(const coop::net::BucketRow& r);
bool KindMatches(void* actor, uint8_t type);
void* ActorOf(uint32_t eid);
bool RecordAwaited(void* actor);
bool SendBatch(coop::net::Session& s, const coop::net::BucketRow* rows, size_t n, int slot);
void ApplyRow(void* actor, const coop::net::BucketRow& r);
void Park(const coop::net::BucketRow& r);
void EndElement(uint32_t eid);
void FillAnswered(uint32_t eid, float level);   // bucket_fill_ask.cpp
void ResetFillAsks();                            // bucket_fill_ask.cpp: the session ended

}  // namespace internal
}  // namespace coop::bucket_sync
