// coop/dev/printer_model_drill_host_noyes.cpp -- the host's half of the printer model drill's noyes arm: it stands a printed
// object and hangs a picture before the guest is in, names both to it, and stands a second model once the guest has answered
// its window No. See coop/dev/printer_model_drill.h.

#include "printer_model_drill_detail.h"

#include "printer_drill_detail.h"

#include "coop/net/session.h"
#include "coop/player/players_registry.h"
#include "coop/session/host_world_settle.h"

#include <string>

namespace coop::dev::printer_model_drill::detail {

namespace PDD = coop::dev::printer_drill::detail;

namespace {

enum class N { Start, Picture, Guest, Answer, Done };
N g_n = N::Start;
std::wstring g_folder;
uint32_t g_first = 0;   // the first object's element

void NGo(N n) {
    g_n = n;
    Go();
}

void Start(coop::net::Session& s) {
    if (!coop::host_world_settle::Settled() || !coop::players::Registry::Get().Local()) {
        Late("the host's world never settled", kJoinBoundMs);
        return;
    }
    if (!RigFolder(g_folder)) return;
    if (s.connected()) {
        Invalid("a guest was in before the host's fixtures stood");
        return;
    }
    SweepModels(g_folder);
    if (!WriteModel(g_folder, "a", 2000) || !WriteModel(g_folder, "b", 2000)) return;
    g_first = Stand("a", 300.f, -100.f);
    if (g_first) NGo(N::Picture);
}

}  // namespace

void HostNoyesStep(coop::net::Session& s) {
    switch (g_n) {
    case N::Start: Start(s); return;
    case N::Picture:
        if (HangPicture(g_folder) == 1) NGo(N::Guest);
        else Late("the picture was never hung");
        return;
    case N::Guest: {
        if (!PDD::HostMayStart(s)) {
            Late("the guest never settled in the world", kJoinBoundMs);
            return;
        }
        SayObject('a', g_first, ModelName("a"));
        const uint32_t frame = HungPieceEid();
        if (!frame) {
            Invalid("the host's frame has no element");
            return;
        }
        Say("frame " + std::to_string(frame));
        NGo(N::Answer);
        return;
    }
    case N::Answer: {
        if (!Seen("noyes-answered")) {
            Late("the guest never answered its window", kJoinBoundMs);
            return;
        }
        const uint32_t eid = Stand("b", 300.f, 100.f);
        if (!eid) return;
        SayObject('b', eid, ModelName("b"));
        NGo(N::Done);
        return;
    }
    case N::Done:
        if (!Seen("done noyes")) {
            Late("the guest never said it was done", kJoinBoundMs);
            return;
        }
        Pass("after a No the files were boxes and an empty paint, no line told of a later model, the Players page counted all "
             "three, and a yes there showed them on the same actors over the same connection");
        return;
    }
}

bool HostNoyesGuestLeft() {
    // Before it stood in the world it is the runner's boot relaunch: what stands is kept for the next.
    if (g_n == N::Answer || g_n == N::Done) Invalid("the guest left before its steps were done");
    return true;
}

void ResetHostNoyes() {
    g_n = N::Start;
    g_folder.clear();
    g_first = 0;
}

}  // namespace coop::dev::printer_model_drill::detail
