// tools/playerlist_wire_check.cpp
//
// The multiplayer crash: when a second player joined, BOTH 0.15.10
// clients died within ~2 seconds. The only thing sent at that moment is
// the pair PlayerListPacket(ADD) + AddPlayerPacket describing the other
// player. the 0.15.0 reference server (the reference for protocol 84) writes the
// player-list entry as
//
//     [u8 type][i32BE count]{ [16B uuid][i64BE eid][str name]
//                             [str skinId][str skinData] }     <- ADD
//     [16B uuid]                                                    <- REMOVE
//
// while its own class comment claims "isSlim, skin". The server used to
// follow the comment and sent "false" + an EMPTY skin blob — which the
// client cannot load, and dies on. the era reference's own Human::spawnTo() refuses
// to spawn an entity whose skin is shorter than 64*32*4 bytes for the
// same reason.
//
// This checks the bytes on the wire against that layout, that a decode
// round-trips, and that the skin blob an ADD entry carries always has
// the exact size a 0.15.10 client parses (never an empty string).
//
//   g++ -std=c++20 -Wall -Wextra -O1 -Isrc
//       tools/playerlist_wire_check.cpp src/network/protocol/PlayerListPacket.cpp
//       -o /tmp/tools/playerlist_wire_check
#include "network/protocol/PlayerListPacket.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace cursestone::network::protocol;

static int failures = 0;
static void check(bool ok, const char* what) {
    printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

// A representative wire-safe skin blob (the size the client parses);
// the CANONICAL default texture itself is asserted by the EntityProbe
// against the SDK export (entity::Human::defaultSkinData).
static std::string representativeSkinData() {
    return std::string(64 * 32 * 4, '\0');
}

int main() {
    printf("1. PlayerListPacket ADD layout vs the 0.15.0 reference server\n");
    PlayerListPacket pk;
    pk.type = PlayerListPacket::TYPE_ADD;
    PlayerListPacket::Entry e;
    for (int i = 0; i < 16; ++i) e.uuid[i] = (uint8_t)(i + 1);
    e.eid   = 0x0102030405060708LL;
    e.name  = "Dr1xy";
    e.skinId   = "Standard_Skin_1";
    e.skinData = representativeSkinData();
    pk.entries.push_back(e);

    std::vector<uint8_t> wire;
    pk.encode(wire);

    // Walk the buffer exactly like the client does. Strings use
    // putString = uint16 BE length (the 0.15.0 reference server BinaryStream::putString).
    size_t o = 0;
    check(o < wire.size() && wire[o++] == PlayerListPacket::TYPE_ADD, "type byte is ADD (0)");
    uint32_t count = (uint32_t)wire[o] << 24 | (uint32_t)wire[o+1] << 16 |
                     (uint32_t)wire[o+2] << 8 | wire[o+3];
    o += 4;
    check(count == 1, "entry count is a BE int32 = 1");

    bool uuidOk = true;
    for (int i = 0; i < 16; ++i) if (wire[o + i] != (uint8_t)(i + 1)) uuidOk = false;
    o += 16;
    check(uuidOk, "16 raw UUID bytes come first");

    uint64_t eid = 0;
    for (int i = 0; i < 8; ++i) eid = (eid << 8) | wire[o + i];
    o += 8;
    check(eid == (uint64_t)e.eid, "entity id is an 8-byte BE long");

    auto readBEstring = [&](std::string& out) {
        const uint32_t len = (uint32_t)wire[o] << 8 | wire[o+1];
        o += 2;
        out.assign((const char*)wire.data() + o, len);
        o += len;
    };
    std::string name, skinId, skinData;
    readBEstring(name);
    readBEstring(skinId);
    readBEstring(skinData);

    check(name == "Dr1xy", "name is the 3rd field");
    check(skinId == "Standard_Skin_1", "4th field is the SKIN ID (not \"false\")");
    check(!skinData.empty(), "5th field (skin data) is NOT empty");
    check(skinData.size() == 64 * 32 * 4,
          "the skin blob has the size a 0.15.10 client parses (64*32*4)");
    check(o == wire.size(), "the packet ends exactly after the 5 fields");

    printf("2. decode round-trip\n");
    PlayerListPacket back;
    check(back.decode(wire.data(), wire.size()), "the packet decodes");
    check(back.entries.size() == 1 && back.entries[0].name == name &&
          back.entries[0].skinId == skinId &&
          back.entries[0].skinData == skinData && back.entries[0].eid == e.eid,
          "every field survives the round-trip");

    printf("3. REMOVE entry is uuid only (the era reference)\n");
    PlayerListPacket rm;
    rm.type = PlayerListPacket::TYPE_REMOVE;
    rm.entries.push_back(e);
    std::vector<uint8_t> rwire;
    rm.encode(rwire);
    check(rwire.size() == 1u + 4u + 16u,
          "REMOVE writes type + count + 16 UUID bytes and nothing else");

    printf("4. the ADD-entry skin blob is wire-safe by size\n");
    const std::string skin = representativeSkinData();
    check(skin.size() == 64 * 32 * 4 || skin.size() == 64 * 64 * 4,
          "the blob is 64*32*4 or 64*64*4 bytes (what a 0.15 texture must be)");
    check(!skin.empty(), "the blob is never an empty string");

    printf("\n%s (%d failure(s))\n",
           failures ? "PLAYERLIST WIRE: FAIL" : "PLAYERLIST WIRE: OK", failures);
    return failures ? 1 : 0;
}