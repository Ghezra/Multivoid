// coop/server_skins/skin_row.h -- the SkinRow message: the judgment of a row at the receive edge and the two its sender
// writes. Pure: bytes in, a verdict out, no engine and no session, so the handler and the boot selftest read one rule.

#pragma once

#include "coop/content_fetch/fetch_types.h"
#include "coop/net/protocol.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace coop::server_skins {

using coop::content_fetch::Id;

struct Row {
    Id          id{};
    uint32_t    bytes = 0;    // 0 with gone
    bool        gone = false;
    std::string title;        // UTF-8, as its sender wrote it; empty with gone
};

// A SkinRow as it is taken: by a guest from the host alone, by the host from a guest, of exactly the row's size, with no unknown flag, a title of 1 to
// kSkinTitleBytes bytes of UTF-8 with zeros behind it and a length of 1 to the skin file's bound; a GONE row has neither.
// Nothing of the payload is used when it answers false.
bool AcceptRow(bool isClient, int senderSlot, const void* payload, size_t len, Row& out);

// The row of a file given out; `title` is cut at kSkinTitleBytes on a character boundary.
coop::net::SkinRowPayload RowPayload(const Id& id, uint32_t bytes, const std::string& title);
// The row of `id` taken back.
coop::net::SkinRowPayload GonePayload(const Id& id);

}  // namespace coop::server_skins
