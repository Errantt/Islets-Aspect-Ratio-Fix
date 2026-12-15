#include "fixtures.h"
#include "core/builtins.h"
#include "core/pe_image.h"
#include "core/yyc_scripts.h"
#include "hooks/gate.h"
#include "hooks/targets.h"

// Review I1: unpacked exes are final at load; anything packed needs decrypted
// built-in registration code AND target bytes that stopped changing.
TEST(gate_truth_table) {
    CHECK(gate::safeToHook("none", false, false));
    CHECK(!gate::safeToHook("steamstub", false, true));
    CHECK(!gate::safeToHook("steamstub", true, false));
    CHECK(gate::safeToHook("steamstub", true, true));
    CHECK(!gate::safeToHook("unknown:.xyz", true, false));
    CHECK(gate::safeToHook("unknown:.xyz", true, true));
}

TEST(gate_snapshot_reads_target_bytes) {
    auto img = PeImage::fromFile(isletsExeBytes());
    if (!img) { CHECK(false); return; }
    std::vector<uint64_t> vas = {0x1402AC6F0ull, 0x1419B3E50ull};
    auto a = gate::snapshot(*img, vas);
    CHECK(a.size() == 2);
    // camera_set_view_size starts with 'sub rsp,0x28' (48 83 EC 28)
    CHECK(a.size() == 2 && a[1][0] == 0x48 && a[1][1] == 0x83 && a[1][2] == 0xEC && a[1][3] == 0x28);
    CHECK(gate::snapshot(*img, vas) == a);
    std::vector<uint64_t> bad = {0x10};
    CHECK(gate::snapshot(*img, bad).empty());  // unreadable target -> empty (never hook)
}

// Encrypted .text with intact .data (what SteamStub looks like before unpack):
// scripts still resolve, built-ins don't, so the gate must refuse.
TEST(gate_refuses_steamstub_with_encrypted_text) {
    std::vector<uint8_t> bytes = isletsExeBytes();
    auto img0 = PeImage::fromFile(bytes);
    if (!img0) { CHECK(false); return; }
    const auto* t = img0->section(".text");
    for (uint32_t i = 0; i < t->rawSize; ++i) bytes[t->rawOffset + i] ^= uint8_t(i * 131 + 7);
    auto img = PeImage::fromFile(bytes);
    if (!img) { CHECK(false); return; }
    CHECK(YycScripts::build(*img).has_value());                         // the trap
    bool builtinsOk = Builtins::build(*img, kTracedBuiltins).has_value();
    CHECK(!builtinsOk);
    CHECK(!gate::safeToHook("steamstub", builtinsOk, true));
}

// Review M7: identical-code-folded targets share a VA; hook once, report aliases.
TEST(targets_dedupe_by_va) {
    std::vector<std::pair<std::string, uint64_t>> in = {{"a", 1}, {"b", 2}, {"c", 1}, {"d", 3}, {"e", 2}};
    auto r = targets::dedupeByVa(in);
    CHECK(r.unique.size() == 3);
    CHECK(r.unique[0].first == "a" && r.unique[1].first == "b" && r.unique[2].first == "d");
    CHECK(r.aliases.size() == 2);
    CHECK(r.aliases[0] == std::make_pair(std::string("c"), std::string("a")));
    CHECK(r.aliases[1] == std::make_pair(std::string("e"), std::string("b")));
}

// Name lookups are retried only while a packed exe may still be decrypting; an
// unpacked exe is final at load, so a miss is final too (no waiting around).
TEST(gate_retries_lookups_only_for_packed_exes) {
    CHECK(!gate::retryLookups("none"));
    CHECK(gate::retryLookups("steamstub"));
    CHECK(gate::retryLookups("unknown:.xyz"));
}
