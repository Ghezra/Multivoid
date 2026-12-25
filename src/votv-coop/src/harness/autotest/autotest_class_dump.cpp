// harness/autotest/autotest_class_dump.cpp -- TEST-ONLY: what a Blueprint class is, read from the running game.
//
// For each name in VOTVCOOP_CLASS_DUMP (comma separated, no _C), the class is loaded from /Game/objects/ and its
// parent chain, its own fields and its own functions are logged, with each function's calls in bytecode order. The
// reverse-engineering read a new sync lane starts from, on one peer, needing no session. Greppable as
// "class_dump:". Gated by VOTVCOOP_RUN_CLASS_DUMP.

#include "harness/autotest.h"

#include "coop/config/config.h"
#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/class_resolve.h"
#include "ue_wrap/core/game_thread.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/reflection.h"
#include "ue_wrap/core/reflection_props.h"
#include "ue_wrap/core/script_calls.h"
#include "ue_wrap/core/script_fingerprint.h"


#include <windows.h>

#include <atomic>
#include <cwctype>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace harness::autotest {
namespace {

namespace R  = ue_wrap::reflection;
namespace SC = ue_wrap::script_calls;

std::wstring CalleeName(const SC::CallSite& s) {
    if (s.callee) return R::ToString(R::NameOf(s.callee));
    R::FName n{};
    n.ComparisonIndex = static_cast<int32_t>(s.nameComparisonIndex);
    n.Number = static_cast<int32_t>(s.nameNumber);
    return R::ToString(n);
}

void DumpClass(const std::wstring& name) {
    const std::wstring path = L"/Game/objects/" + name + L"." + name + L"_C";
    void* cls = ue_wrap::asset_load::LoadObjectByPath(path.c_str());
    if (!cls) cls = R::FindClass(name.c_str());   // a native class (a plugin's), already loaded, by its bare name
    if (!cls) { UE_LOGW("class_dump: %ls did not load", path.c_str()); return; }
    std::wstring chain;
    for (void* c = R::SuperStructOf(cls); c; c = R::SuperStructOf(c)) chain += L" < " + R::ToString(R::NameOf(c));
    UE_LOGI("class_dump: == %ls%ls", name.c_str(), chain.c_str());
    for (const R::StructFieldInfo& f : R::EnumerateStructFields(cls))
        UE_LOGI("class_dump: %ls field %ls off=0x%x size=%d", name.c_str(), f.name.c_str(), f.offset, f.size);
    for (const R::ObjectRef& o : R::ChildObjectsOf(cls)) {
        if (o.className != L"Function") continue;
        std::vector<SC::CallSite> calls;
        std::wstring list;
        if (SC::EnumerateCalls(o.object, calls))
            for (const SC::CallSite& s : calls) list += L" " + CalleeName(s);
        UE_LOGI("class_dump: %ls fn %ls calls:%ls", name.c_str(), o.name.c_str(), list.c_str());
    }
}

}  // namespace

DWORD WINAPI ClassDumpThread(LPVOID /*arg*/) {
    const std::string list = coop::config::ReadEnv("VOTVCOOP_CLASS_DUMP");
    ::Sleep(15000);   // the world up: the class set is what the game loads
    // A substring search over every loaded Blueprint class's own fields and functions, for a state whose class is
    // not yet known. VOTVCOOP_CLASS_GREP, lower case.
    const std::string grep = coop::config::ReadEnv("VOTVCOOP_CLASS_GREP");
    if (!grep.empty()) {
        const std::wstring needle(grep.begin(), grep.end());
        auto has = [&needle](std::wstring s) {
            for (wchar_t& c : s) c = static_cast<wchar_t>(::towlower(c));
            return s.find(needle) != std::wstring::npos;
        };
        ue_wrap::game_thread::RunAndWait([&](std::atomic<int>& d) {
            for (void* cls : R::FindObjectsByClass(L"BlueprintGeneratedClass")) {
                const std::wstring name = R::ToString(R::NameOf(cls));
                if (has(name)) UE_LOGI("class_dump: grep class %ls", name.c_str());
                for (const R::StructFieldInfo& f : R::EnumerateStructFields(cls))
                    if (has(f.name)) UE_LOGI("class_dump: grep %ls field %ls size=%d", name.c_str(), f.name.c_str(), f.size);
                for (const R::ObjectRef& o : R::ChildObjectsOf(cls))
                    if (o.className == L"Function" && has(o.name)) UE_LOGI("class_dump: grep %ls fn %ls", name.c_str(), o.name.c_str());
            }
            d.store(1);
        });
    }
    // Every function of one loaded class as readable bytecode text, to a file: the way to read which body writes
    // a field. VOTVCOOP_CLASS_SCRIPT names the class, VOTVCOOP_CLASS_SCRIPT_OUT the file.
    const std::string scriptCls = coop::config::ReadEnv("VOTVCOOP_CLASS_SCRIPT");
    const std::string scriptOut = coop::config::ReadEnv("VOTVCOOP_CLASS_SCRIPT_OUT");
    if (!scriptCls.empty() && !scriptOut.empty()) {
        const std::wstring w(scriptCls.begin(), scriptCls.end());
        ue_wrap::game_thread::RunAndWait([&](std::atomic<int>& d) {
            std::ofstream out(scriptOut, std::ios::binary | std::ios::trunc);
            void* cls = R::FindClass(w.c_str());
            if (cls) {
                for (const R::ObjectRef& o : R::ChildObjectsOf(cls)) {
                    if (o.className != L"Function") continue;
                    const ue_wrap::script_fingerprint::Result r = ue_wrap::script_fingerprint::Of(o.object);
                    out << "=== " << std::string(o.name.begin(), o.name.end()) << '\n' << r.text << '\n';
                }
            }
            UE_LOGI("class_dump: script of %ls written (class %hs)", w.c_str(), cls ? "found" : "NOT loaded");
            d.store(1);
        });
    }
    // The game's class tree from the asset registry, loaded or not: VOTVCOOP_CLASS_TREE names the file, one
    // `class<TAB>parent<TAB>native` line per Blueprint under /Game/objects/.
    const std::string treeOut = coop::config::ReadEnv("VOTVCOOP_CLASS_TREE");
    if (!treeOut.empty()) {
        ue_wrap::game_thread::RunAndWait([&](std::atomic<int>& d) {
            std::wofstream out(treeOut, std::ios::trunc);
            const auto rows = ue_wrap::class_resolve::RegistryParents();
            for (const auto& r : rows) out << r.cls << L"\t" << r.parent << L"\t" << (r.native ? 1 : 0) << L"\n";
            UE_LOGI("class_dump: the class tree written, %zu Blueprint(s)", rows.size());
            d.store(1);
        });
    }
    // Classes by name, loaded through the class resolver, before the every-loaded pass below so it sees them:
    // VOTVCOOP_CLASS_SCRIPT_NAMES names a file, one class name with its _C a line, and each lands as
    // <VOTVCOOP_CLASS_SCRIPT_DIR>/<class>.txt under a "parent <name>" line. With VOTVCOOP_CLASS_SCRIPT_OFFSETS set the
    // statements are written in memory order at their real byte offsets, an ubergraph's entries first: what a family's
    // entry list (coop/creatures/npc_mirror_families) is written from.
    const std::string namesFile = coop::config::ReadEnv("VOTVCOOP_CLASS_SCRIPT_NAMES");
    const std::string namesDir = coop::config::ReadEnv("VOTVCOOP_CLASS_SCRIPT_DIR");
    const bool offsets = !coop::config::ReadEnv("VOTVCOOP_CLASS_SCRIPT_OFFSETS").empty();
    if (!namesFile.empty() && !namesDir.empty()) {
        std::ifstream in(namesFile);
        std::string name;
        size_t written = 0, missed = 0;
        while (std::getline(in, name)) {
            while (!name.empty() && (name.back() == '\r' || name.back() == ' ')) name.pop_back();
            if (name.empty()) continue;
            const std::wstring w(name.begin(), name.end());
            ue_wrap::game_thread::RunAndWait([&](std::atomic<int>& d) {
                const ue_wrap::class_resolve::Resolved r = ue_wrap::class_resolve::ResolveClass(
                    w.c_str(), ue_wrap::class_resolve::AnyFamily(), ue_wrap::class_resolve::Load::Immediate);
                void* const cls = r.state == ue_wrap::class_resolve::ClassState::Found ? r.cls : nullptr;
                if (cls) {
                    std::ofstream out(namesDir + "/" + name + ".txt", std::ios::binary | std::ios::trunc);
                    void* const parent = R::SuperStructOf(cls);
                    const std::wstring pn = parent ? R::ToString(R::NameOf(parent)) : L"";
                    out << "parent " << std::string(pn.begin(), pn.end()) << '\n';
                    for (const R::ObjectRef& o : R::ChildObjectsOf(cls)) {
                        if (o.className != L"Function") continue;
                        out << "=== " << std::string(o.name.begin(), o.name.end()) << '\n'
                            << (offsets ? ue_wrap::script_fingerprint::ListingOf(o.object)
                                        : ue_wrap::script_fingerprint::Of(o.object).text)
                            << '\n';
                    }
                    ++written;
                } else {
                    ++missed;
                    UE_LOGI("class_dump: class %ls did NOT load", w.c_str());
                }
                d.store(1);
            });
        }
        UE_LOGI("class_dump: scripts by name written, %zu class(es), %zu did not load", written, missed);
    }
    // Every loaded Blueprint class's functions as text, one file per class, into VOTVCOOP_CLASS_SCRIPT_ALL (a folder):
    // the way to find which class calls a function or names a class, by a text search over the lot.
    const std::string allDir = coop::config::ReadEnv("VOTVCOOP_CLASS_SCRIPT_ALL");
    if (!allDir.empty()) {
        size_t n = 0;
        std::vector<void*> classes = R::FindObjectsByClass(L"BlueprintGeneratedClass");
        for (void* w : R::FindObjectsByClass(L"WidgetBlueprintGeneratedClass")) classes.push_back(w);   // the UI's too
        for (void* cls : classes) {
            ue_wrap::game_thread::RunAndWait([&](std::atomic<int>& d) {
                const std::wstring name = R::ToString(R::NameOf(cls));
                std::ofstream out(allDir + "/" + std::string(name.begin(), name.end()) + ".txt",
                                  std::ios::binary | std::ios::trunc);
                for (const R::ObjectRef& o : R::ChildObjectsOf(cls)) {
                    if (o.className != L"Function") continue;
                    const ue_wrap::script_fingerprint::Result r = ue_wrap::script_fingerprint::Of(o.object);
                    out << "=== " << std::string(o.name.begin(), o.name.end()) << '\n' << r.text << '\n';
                }
                ++n;
                d.store(1);
            });
        }
        UE_LOGI("class_dump: every loaded Blueprint class's script written, %zu class(es)", n);
    }
    // The same text for classes nothing has loaded yet, in one launch: VOTVCOOP_CLASS_SCRIPT_PATHS lists object paths,
    // comma separated, and each lands as <VOTVCOOP_CLASS_SCRIPT_DIR>/<class>_script.txt.
    const std::string scriptPaths = coop::config::ReadEnv("VOTVCOOP_CLASS_SCRIPT_PATHS");
    const std::string scriptDir = coop::config::ReadEnv("VOTVCOOP_CLASS_SCRIPT_DIR");
    if (!scriptPaths.empty() && !scriptDir.empty()) {
        std::stringstream paths(scriptPaths);
        std::string path;
        while (std::getline(paths, path, ',')) {
            const std::wstring w(path.begin(), path.end());
            ue_wrap::game_thread::RunAndWait([&](std::atomic<int>& d) {
                void* cls = ue_wrap::asset_load::LoadObjectByPath(w.c_str());
                if (cls) {
                    const std::wstring name = R::ToString(R::NameOf(cls));
                    std::ofstream out(scriptDir + "/" + std::string(name.begin(), name.end()) + "_script.txt",
                                      std::ios::binary | std::ios::trunc);
                    for (const R::ObjectRef& o : R::ChildObjectsOf(cls)) {
                        if (o.className != L"Function") continue;
                        const ue_wrap::script_fingerprint::Result r = ue_wrap::script_fingerprint::Of(o.object);
                        out << "=== " << std::string(o.name.begin(), o.name.end()) << '\n' << r.text << '\n';
                    }
                }
                UE_LOGI("class_dump: script of %ls %hs", w.c_str(), cls ? "written" : "did NOT load");
                d.store(1);
            });
        }
    }
    std::stringstream ss(list);
    std::string one;
    while (std::getline(ss, one, ',')) {
        const std::wstring w(one.begin(), one.end());
        ue_wrap::game_thread::RunAndWait([&w](std::atomic<int>& d) { DumpClass(w); d.store(1); });
    }
    UE_LOGI("class_dump: DONE");
    return 0;
}

}  // namespace harness::autotest
