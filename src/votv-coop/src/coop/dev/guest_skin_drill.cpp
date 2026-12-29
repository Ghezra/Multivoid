// coop/dev/guest_skin_drill.cpp -- see coop/dev/guest_skin_drill.h.

#include "coop/dev/guest_skin_drill.h"

#include "own_skin_drill_detail.h"  // the body checks, and the drill's files taken out
#include "drill_creature_stage.h"   // the peers stood ready, frames waited (src-local)
#include "drill_turns.h"            // the verdict and slot 1's turns (src-local)

#include "harness/autotest.h"  // IsClientRole
#include "harness/autotest/peer_signal.h"
#include "harness/session_runtime.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/frame_gaps.h"
#include "coop/dev/presented_frame.h"
#include "coop/dev/server_skin_red.h"
#include "coop/mod_data/data_place.h"
#include "coop/net/session.h"
#include "coop/net/sha256.h"
#include "coop/player/local_body.h"
#include "coop/player/players_registry.h"
#include "coop/player/remote_player.h"
#include "coop/player/roster_ledger.h"
#include "coop/player/skin_registry.h"
#include "coop/player/skin_shown.h"
#include "coop/server_skins/server_skins.h"
#include "coop/skin_convert/formula_model.h"
#include "coop/skin_convert/skin_convert.h"
#include "coop/text/utf8_codec.h"
#include "ue_wrap/core/log.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

namespace coop::dev::guest_skin_drill {
namespace {

namespace CF  = coop::config;
namespace CR  = coop::config_registry;
namespace CFe = coop::content_fetch;
namespace fs  = std::filesystem;
namespace LB  = coop::local_body;
namespace OS  = coop::dev::own_skin_drill;
namespace PS  = harness::autotest::peer_signal;
namespace Red = coop::dev::server_skin_red;
namespace SH  = coop::skin_shown;
namespace SS  = coop::server_skins;
namespace ST  = coop::dev::drill_stage;
namespace TU  = coop::dev::drill_turns;

constexpr const char* kTag = "guest-skin";
constexpr const char* kStem1 = "guest_skin";   // slot 1's signals
constexpr const char* kStem2 = "guest_skin2";  // slot 2's
constexpr const char* kShipped = "kerfur_ariral";
constexpr int kLong = 300, kShort = 120;  // seconds; a bound only says INVALID

std::string g_pick, g_backup;  // the settings at boot, set back at the end

std::string Row() { return CF::ResolveEnum(CR::rows::guest_skin_drill); }
std::string RedRow() { return CF::ResolveEnum(CR::rows::guest_skin_drill_red); }
coop::net::Session& S() { return harness::session_runtime::Session(); }

// ---- the files: 'A', 'B', 'C', and 'X', an adult one, the same bytes on every PC ----

std::vector<uint8_t> BytesOf(char letter) {
    const coop::skin_convert::FormulaModel model = coop::skin_convert::MakeFormulaModel(false);
    coop::skin_convert::Options options;
    options.title = std::string("guest skin ") + letter;
    options.adult = letter == 'X';
    coop::skin_convert::Result made;
    coop::skin_convert::Convert(model.model.data(), model.model.size(), nullptr, 0, options, made);
    return std::move(made.file);
}

CFe::Id IdOf(char letter) {
    CFe::Id id{};
    const std::vector<uint8_t> data = BytesOf(letter);
    if (data.empty() || !coop::net::Sha256(data.data(), data.size(), id.data())) UE_LOGW("guest_skin_drill: no file %c", letter);
    return id;
}

std::string NameOf(char letter) { return coop::skins::FileSkinName(IdOf(letter)); }

bool PutFile(char letter) {
    const std::wstring& data = coop::data_place::PersonalDir();
    const std::vector<uint8_t> bytes = BytesOf(letter);
    if (data.empty() || bytes.empty()) return false;
    std::error_code ec;
    const fs::path dir = fs::path(data) / L"skins";
    fs::create_directories(dir, ec);
    const std::string leaf = OS::Leaf(std::string("guest_") + letter);
    std::ofstream file(dir / coop::text::FromUtf8Lossy(leaf.data(), leaf.size()), std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return file.good();
}

// ---- reads, on the game thread ----

void* CopyOf(int slot) {
    coop::RemotePlayer* const rp = coop::players::Registry::Get().Puppet(static_cast<uint8_t>(slot));
    return rp && rp->valid() ? rp->GetActor() : nullptr;
}

const coop::net::SkinRecord& RecordOf(int slot) { return coop::roster_ledger::Get(slot).record; }

bool Names(const coop::net::SkinRecord& record, const CFe::Id& id) {
    return record.tag == coop::net::kSkinTagServer &&
           record.value == std::string(reinterpret_cast<const char*>(id.data()), id.size());
}

bool RowStands(const CFe::Id& id) {
    bool held = false;
    return SS::dev::RowOf(id, held);
}

// ---- waits: "ok", "FAIL ..." or "INVALID ..." ----

bool Ok(const std::string& answer) { return answer == "ok"; }

std::string Until(const std::string& what, int seconds, const std::function<bool()>& done,
                  const std::function<std::string()>& bad = [] { return std::string(); }) {
    std::string why;
    const bool met = TU::Poll(what.c_str(), seconds, [&] {
        why = bad();
        return !why.empty() || done();
    });
    if (!why.empty()) return why;
    return met ? "ok" : "INVALID never came: " + what;
}

std::string Converged(uint32_t n) {
    uint32_t from = 0;
    TU::OnGT([&] { from = SH::Converges(); });
    return Until("the shown skins' converge", 60, [&] { return SH::Converges() >= from + n; });
}

// This machine's copy of `slot` comes to wear the file. On a guest a record that names a file whose row does not stand is
// a fault at once, the row being sent first; on the host so is a file held of a slot whose record does not name it.
std::string Sees(int slot, char letter) {
    const CFe::Id id = IdOf(letter);
    const std::string name = coop::skins::FileSkinName(id);
    const bool host = !harness::autotest::IsClientRole();
    return Until(TU::Text("slot %d in the file %c", slot, letter), kLong,
                 [&] {
                     void* const body = CopyOf(slot);
                     return body && OS::WearsFile(body, name);
                 },
                 [&] {
                     if (Names(RecordOf(slot), id) && !RowStands(id))
                         return TU::Text("FAIL the record of slot %d names the file %c and no row of it stands", slot, letter);
                     if (host && SS::dev::HoldsOf(slot) && RecordOf(slot).tag == coop::net::kSkinTagOwn)
                         return TU::Text("FAIL the host holds the file of slot %d and its record does not name it", slot);
                     return std::string();
                 });
}

// This machine's copy of `slot` comes to wear the backup its record names, a shipped pick having become it, and the record
// names no file of the server.
std::string SeesBackup(int slot) {
    return Until(TU::Text("slot %d in its backup", slot), kShort, [&] {
        void* const body = CopyOf(slot);
        const coop::net::SkinRecord& record = RecordOf(slot);
        const char* const backup = record.backup ? coop::skins::ShippedName(record.backup) : coop::skins::kNativeSkinName;
        return body && backup && record.tag == coop::net::kSkinTagOwn && OS::WearsShipped(body, backup);
    });
}

// ---- a guest ----

std::string Pick(char letter) {
    const std::string name = letter == '-' ? std::string(kShipped) : NameOf(letter);
    if (letter != '-') {
        std::string listed;
        if (!OS::Listed(std::string("guest_") + letter, listed) || listed != name) return "INVALID the file is not listed";
    }
    TU::OnGT([&] { LB::RequestSkin(name); });
    return Until("this player's own body in the pick", kLong, [&] {
        void* const me = OS::MyBody();
        return me && (letter == '-' ? OS::WearsShipped(me, name) : OS::WearsFile(me, name));
    });
}

std::string NoRow(char letter) {
    const CFe::Id id = IdOf(letter);
    bool stands = false;
    TU::OnGT([&] { stands = RowStands(id); });
    return stands ? TU::Text("FAIL a row of the file %c stands", letter) : "ok";
}

std::string Run(int, const std::string& command) {
    const std::vector<std::string> words = TU::Split([&] {
        std::string list = command;
        for (char& c : list)
            if (c == ' ') c = ',';
        return list;
    }());
    const std::string verb = words.empty() ? std::string() : words[0];
    const int slot = words.size() > 1 ? std::atoi(words[1].c_str()) : 0;
    const char last = words.size() > 1 ? words.back()[0] : '-';
    if (verb == "pick") return Pick(last);
    if (verb == "sees") return Sees(slot, last);
    if (verb == "joined") {  // the join brings the roster first and the rows after it
        const std::string row = Until("the row of the join", kLong, [&] { return RowStands(IdOf(last)); });
        return Ok(row) ? Sees(slot, last) : row;
    }
    if (verb == "backup") return SeesBackup(slot);
    if (verb == "norow") return NoRow(last);
    if (verb == "rowgone") return Until("the row's end", kShort, [&] { return !RowStands(IdOf(last)); });
    if (verb == "forge") {  // an adult file is offered as any other
        TU::OnGT([] { Red::Set(Red::Arm::ListAdult, true); });
        return Pick(last);
    }
    if (verb == "restore") {
        TU::OnGT([] {
            LB::RequestSkin(g_pick.empty() || coop::skins::IsFileSkin(g_pick) ? coop::skins::kNativeSkinName : g_pick);
            if (!g_backup.empty()) LB::RequestBackupSkin(g_backup);
        });
        OS::TakeOut();
        return "ok";
    }
    return "INVALID unknown command";
}

// ---- the host ----

// Slot 2's turns, numbered apart from slot 1's, which drill_turns counts.
bool Asked2(const std::string& command) {
    static int s_seq = 0;
    const std::string n = std::to_string(++s_seq);
    PS::Mark((std::string(kStem2) + "_cmd" + n).c_str(), command);
    std::string answer;
    for (int i = 0; i < 9000; ++i) {  // the bound only says INVALID
        if (PS::Peek((std::string(kStem2) + "_ack" + n).c_str(), answer)) break;
        ::Sleep(100);
    }
    if (Ok(answer)) return true;
    if (answer.rfind("FAIL ", 0) == 0) TU::Fail("slot 2: %s", answer.c_str() + 5);
    else TU::Invalid("slot 2, '%s': %s", command.c_str(), answer.empty() ? "no answer" : answer.c_str());
    return false;
}

bool Asked1(const std::string& command) { return TU::Asked(command, 900); }

bool Mine(const std::string& answer) {
    if (Ok(answer)) return true;
    if (answer.rfind("FAIL ", 0) == 0) TU::Fail("%s", answer.c_str() + 5);
    else TU::Invalid("%s", answer.c_str());
    return false;
}

void SetRule(bool on) {
    TU::OnGT([&] { CF::SetValue(CR::rows::content_guest_skins, on ? "1" : "0"); });
}

uint32_t Held() {
    uint32_t held = 0;
    TU::OnGT([&] { held = SS::dev::HeldFiles(); });
    return held;
}

bool Holds(uint32_t want, const char* when) {
    const uint32_t held = Held();
    if (held == want) return true;
    TU::Fail("the host holds %u guests' file(s) %s, not %u", held, when, want);
    return false;
}

bool Step(const char* name, const std::function<bool()>& run) {
    TU::StepIs(name);
    if (!run()) return false;
    TU::StepPassed();
    return true;
}

bool Steps() {
    if (!ST::HostUp() || !ST::GuestAlive()) return false;
    if (!Step("host-sees", [] { return Asked1("pick A") && Mine(Sees(1, 'A')) && Holds(1, "with one worn"); })) return false;
    if (!Step("late", [] {
            return PS::Await((std::string(kStem2) + "_hello").c_str(), 900) && Asked2("joined 1 A") && Asked1("norow A");
        })) return false;
    // The third file's row is sent after the first one's end, in one lane: with it standing the first is judged.
    if (!Step("change", [] {
            return Asked1("pick B") && Mine(Sees(1, 'B')) && Asked2("sees 1 B") && Asked1("pick C") && Mine(Sees(1, 'C')) &&
                   Asked2("sees 1 C") && Asked2("norow A") && Holds(1, "after two changes");
        })) return false;
    if (!Step("shared", [] {
            return Asked2("pick C") && Mine(Sees(2, 'C')) && Asked1("sees 2 C") && Holds(1, "for one file on two players") &&
                   Asked1("pick -") && Asked2("rowgone C") && Mine(Sees(2, 'C')) && Asked1("sees 2 C") &&
                   Holds(1, "with one wearer left");
        })) return false;
    if (!Step("rule", [] {
            SetRule(false);
            if (!Mine(Converged(2)) || !Holds(0, "with the rule off") || !Mine(SeesBackup(2)) || !Asked1("backup 2") ||
                !Asked1("rowgone C")) return false;
            SetRule(true);
            return Mine(Sees(2, 'C')) && Asked1("sees 2 C");
        })) return false;
    if (!Step("adult", [] {
            if (!Asked1("pick X") || !Mine(SeesBackup(1)) || !Holds(1, "with an adult one worn")) return false;
            if (!Asked1("pick -") || !Asked1("forge X")) return false;
            return Mine(Until("the host's refusal of the adult file", kLong, [] { return SS::dev::GuestRefusedAsAdult(); },
                              [] {
                                  return SS::dev::HeldFiles() > 1 ? std::string("FAIL the host took an adult file")
                                                                  : std::string();
                              })) && Mine(SeesBackup(1));
        })) return false;
    return Step("leave", [] {
        bool kicked = false;
        TU::OnGT([&] { kicked = S().Kick(2, coop::net::EndReason::KickedByHost, "the guest skin drill's slot 2 leaves"); });
        if (!kicked || !TU::Poll("slot 2 to leave", kShort, [] { return !S().IsSlotWorldReady(2) && !CopyOf(2); })) {
            TU::Invalid("slot 2 never left");
            return false;
        }
        return Holds(0, "after its wearer left") && Asked1("rowgone C");
    });
}

}  // namespace

void StageAtBoot() {
    if (Row() == "off") return;
    if (CF::ReadEnv("VOTVCOOP_CAN_EPOCH").empty()) {
        UE_LOGW("guest_skin_drill: guest_skin_drill is ignored outside a process the test rig started");
        return;
    }
    coop::dev::presented_frame::Need("frame_gaps/guest_skin_drill");
    Red::Set(Red::Arm::SpoilReading, true);  // on every peer: a skin is built all the same
    const std::string red = RedRow();
    if (!harness::autotest::IsClientRole()) {
        if (red != "off") UE_LOGW("guest_skin_drill: red %hs is on -- a rule of the host's is broken on purpose", red.c_str());
        if (red == "rows") Red::Set(Red::Arm::SkipRows, true);
        if (red == "record") Red::Set(Red::Arm::SkipRecord, true);
        if (red == "back") Red::Set(Red::Arm::SkipTakeBack, true);
        if (red == "rule") Red::Set(Red::Arm::SkipRule, true);
        if (red == "mark") Red::Set(Red::Arm::SkipMark, true);
        return;
    }
    g_pick = CF::ReadPlayerSkin();
    g_backup = CF::ReadBackupSkin(g_pick);
    OS::TakeOut();
    for (const char letter : {'A', 'B', 'C', 'X'})
        if (!PutFile(letter)) UE_LOGW("guest_skin_drill: the file %c could not be made", letter);
    CF::SetValue(CR::rows::player_backup_skin, OS::kBackup);
}

DWORD WINAPI Thread(LPVOID) {
    if (Row() == "off" || CF::ReadEnv("VOTVCOOP_CAN_EPOCH").empty()) return 0;
    coop::dev::frame_gaps::Start();
    if (harness::autotest::IsClientRole()) {
        // Which of the two this is, once it is told its slot: the first joined is slot 1.
        TU::Open(kTag, kStem1);
        if (!TU::Poll("this guest's join", 900, [] { return ST::GuestReady(); })) return 0;
        uint8_t slot = 0;
        TU::OnGT([&] { slot = coop::players::Registry::Get().LocalPeerId(); });
        TU::Open(kTag, slot == 1 ? kStem1 : kStem2);
        TU::RunGuest(&ST::GuestReady, "", [] {}, &Run);
        return 0;
    }
    TU::Open(kTag, kStem1);
    const bool met = PS::Begin(kTag);
    const bool passed = met && Steps();
    SetRule(true);
    if (passed && Asked1("restore")) TU::PassAll();
    else if (met) TU::Send("restore");
    return 0;
}

}  // namespace coop::dev::guest_skin_drill
