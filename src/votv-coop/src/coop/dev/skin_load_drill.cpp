// coop/dev/skin_load_drill.cpp -- see coop/dev/skin_load_drill.h. The drill's plumbing (its rows, its verdicts, its cleanup)
// and the skins: one worker thread that reads, checks and builds the files, and the game thread's steps that write, mount, load,
// texture, wear and let go of them. The arms are skin_load_drill_steps.cpp.

#include "coop/dev/skin_load_drill.h"

#include "skin_load_drill_detail.h"

#include "coop/config/config.h"
#include "coop/config/config_registry.h"
#include "coop/dev/presented_frame.h"
#include "coop/session/rig_verdict.h"
#include "coop/skin_file/skin_file.h"
#include "coop/skin_file/skin_file_build.h"
#include "coop/text/utf8_codec.h"

#include "ue_wrap/actors/puppet.h"
#include "ue_wrap/core/asset_load.h"
#include "ue_wrap/core/cached_obj_ref.h"
#include "ue_wrap/core/gc_pin.h"
#include "ue_wrap/core/log.h"
#include "ue_wrap/core/pak_mount.h"
#include "ue_wrap/core/paths.h"
#include "ue_wrap/engine/engine_component.h"
#include "ue_wrap/engine/umg_build.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <thread>

namespace coop::dev::skin_load_drill {
namespace detail {
namespace {

namespace RV = coop::rig_verdict;
namespace SF = coop::skin_file;
namespace PM = ue_wrap::pak_mount;
namespace E = ue_wrap::engine;
namespace Pup = ue_wrap::puppet;
namespace mesh_package = ue_wrap::skeletal_mesh_package;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

constexpr const char* kTag = "skin-load";
constexpr const wchar_t* kMountPoint = L"../../../";   // the pak's own mount point (skin_file_build.cpp)
constexpr int kLoadTicks = 60;                        // ticks a mesh may take to load after its mount

// One skin. The worker fills the first group and then sets `done`; the game thread reads them after it sees `done`.
struct Skin {
    std::string file;
    std::atomic<bool> done{false};
    std::string why;                        // the worker's failure, empty when built
    bool unread = false;                    // the failure is the file's read, not the skin's
    double checkMs = 0, buildMs = 0;
    std::string id;                         // the skin's id, 64 hex digits
    std::vector<uint8_t> pak, picture;

    fs::path pakPath;
    bool mounted = false;
    double writeMs = 0, mountMs = 0, loadMs = 0, texMs = 0;
    int loadTicks = 0;
    ue_wrap::CachedObjRef mesh, texture;
    ue_wrap::GcPin meshPin, texturePin;
};

enum class MakeStep { Write, Mount, Load, Texture };

std::array<Skin, kSkins> g_skins;
int g_count = 0, g_next = 0;
MakeStep g_step = MakeStep::Write;
fs::path g_built;                           // ModDataDir()/skins/built, empty when the data folder is unknown
std::atomic<bool> g_stop{false};
struct Worker {
    std::thread thread;
    ~Worker() {                             // the process ends under it: joining here could deadlock at unload
        g_stop.store(true);
        if (thread.joinable()) thread.detach();
    }
} g_worker;
mesh_package::SkeletonData g_skeleton;      // written before the worker starts, then read by it alone
int g_remountTicks = -1;                    // -1: not mounted again yet

bool g_finished = false;

double Ms(Clock::time_point from) {
    return std::chrono::duration<double, std::milli>(Clock::now() - from).count();
}

std::wstring Widen(const std::string& ascii) { return std::wstring(ascii.begin(), ascii.end()); }

std::string Hex(const std::array<uint8_t, 32>& bytes) {
    static const char kDigits[] = "0123456789abcdef";
    std::string out;
    for (const uint8_t b : bytes) {
        out.push_back(kDigits[b >> 4]);
        out.push_back(kDigits[b & 0xF]);
    }
    return out;
}

std::wstring MeshPath(const Skin& s) {
    return L"/Game/Mods/MVSkins/" + Widen(s.id) + L".kerfurOmega_KelSkin";
}

// The red: the first triangle of the file's list is given a point the file does not have, one byte changed. False when the
// bytes are too short to hold the list (the check refuses them as they are).
bool Damage(std::vector<uint8_t>& data) {
    if (data.size() < 8) return false;
    const size_t title = data[7];
    const size_t counts = 8 + title;
    if (data.size() < counts + 8) return false;
    const size_t points = data[counts] | (data[counts + 1] << 8);
    const size_t first = counts + 8 + 16 * points + 1;   // the high byte of the first triangle's first point
    if (data.size() <= first) return false;
    data[first] = 0xFF;
    return true;
}

// The worker: every file in turn, read and checked, then built. A refusal ends it, as it ends the drill.
void Work(std::wstring dir, int count, bool red) {
    for (int i = 0; i < count && !g_stop.load(); ++i) {
        Skin& s = g_skins[static_cast<size_t>(i)];
        const auto t0 = Clock::now();
        std::ifstream in(fs::path(dir) / Widen(s.file), std::ios::binary);
        std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (!in || data.empty()) {
            s.why = "could not be read";
            s.unread = true;
        } else {
            if (red && i == 0 && !Damage(data)) s.why = "is too short to damage";
            if (s.why.empty()) {
                SF::Skin skin;
                const SF::Refusal refused = SF::Check(data.data(), data.size(), skin);
                s.checkMs = Ms(t0);
                if (refused != SF::Refusal::None) {
                    s.why = std::string("the check refused it: ") + SF::RefusalName(refused);
                } else {
                    const auto t1 = Clock::now();
                    SF::Built built;
                    const char* const wrong = SF::BuildPak(skin, g_skeleton, built);
                    s.buildMs = Ms(t1);
                    if (wrong) {
                        s.why = std::string("the pak was not built: ") + wrong;
                    } else {
                        s.id = Hex(skin.id);
                        s.pak = std::move(built.pak);
                        s.picture = std::move(skin.picture);
                    }
                }
            }
        }
        const bool failed = !s.why.empty();
        s.done.store(true, std::memory_order_release);
        if (failed) return;
    }
}

void JoinWorker() {
    g_stop.store(true);
    if (g_worker.thread.joinable()) g_worker.thread.join();
    g_stop.store(false);
}

void EmptyBuilt() {
    if (g_built.empty()) return;
    std::error_code ec;
    std::vector<fs::path> files;
    for (const fs::directory_entry& e : fs::directory_iterator(g_built, ec)) files.push_back(e.path());
    int kept = 0;
    for (const fs::path& f : files)
        if (!fs::remove(f, ec)) ++kept;
    if (kept) UE_LOGW("[SKIN-LOAD] %d file(s) of the built folder could not be removed", kept);
}

// The pak written beside itself and renamed into place.
bool WritePak(Skin& s) {
    const fs::path to = g_built / (Widen(s.id) + L".pak");
    const fs::path tmp = g_built / (Widen(s.id) + L".pak.tmp");
    std::error_code ec;
    fs::create_directories(g_built, ec);
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(s.pak.data()), static_cast<std::streamsize>(s.pak.size()));
        if (!out) return false;
    }
    fs::rename(tmp, to, ec);
    if (ec) return false;
    s.pakPath = to;
    return true;
}

bool MountSkin(Skin& s) {
    if (!PM::MountAt(s.pakPath.generic_wstring(), kMountPoint)) return false;
    s.mounted = true;
    return true;
}

// The mesh loaded and pinned; false while it is not there.
bool LoadMesh(Skin& s) {
    void* const mesh = ue_wrap::asset_load::LoadObjectByPath(MeshPath(s).c_str());
    if (!mesh || !s.meshPin.Pin(mesh)) return false;
    s.mesh.Set(mesh);
    return true;
}

bool MakeTexture(Skin& s) {
    void* const tex = ue_wrap::umg::CreateTextureFromImageBytes(s.picture.data(), s.picture.size());
    if (!tex || !s.texturePin.Pin(tex)) return false;
    s.texture.Set(tex);
    return true;
}

void Cleanup() {
    StepsCleanup();
    SkinsEnd();
}

void Say(RV::Outcome o, const char* fmt, va_list ap) {
    char buf[320];
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    if (g_finished) return;
    g_finished = true;
    Cleanup();
    RV::Say(kTag, o, "%s", buf);
    ue_wrap::log::Flush();
}

}  // namespace

Arm ArmOf() {
    static const Arm arm = [] {
        const std::string v = coop::config::ResolveEnum(::coop::config_registry::rows::skin_load_drill);
        if (v == "cost") return Arm::Cost;
        if (v == "look") return Arm::Look;
        return Arm::Off;
    }();
    return arm;
}

std::wstring SkinDir() {
    static const std::wstring dir = [] {
        const std::string v = coop::config::ResolveString(::coop::config_registry::rows::skin_load_dir);
        return coop::text::FromUtf8Lossy(v.data(), v.size());
    }();
    return dir;
}

uint64_t NowMs() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count());
}

bool Finished() { return g_finished; }

void Fact(const char* fmt, ...) {
    char buf[500];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    UE_LOGI("[SKIN-LOAD] %s", buf);
}

void Fail(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    Say(RV::Outcome::Fail, fmt, ap);
    va_end(ap);
}

void Invalid(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    Say(RV::Outcome::Invalid, fmt, ap);
    va_end(ap);
}

void Pass(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    Say(RV::Outcome::Pass, fmt, ap);
    va_end(ap);
}

void SkinsBegin(const std::vector<std::string>& files, const mesh_package::SkeletonData& skeleton) {
    SkinsEnd();
    const std::wstring data = ue_wrap::paths::ModDataDir();
    if (data.empty()) {
        Invalid("the mod's data folder is unknown");
        return;
    }
    g_built = fs::path(data) / L"skins" / L"built";
    EmptyBuilt();   // an earlier run's paks
    g_count = static_cast<int>(files.size() < kSkins ? files.size() : kSkins);
    for (int i = 0; i < g_count; ++i) g_skins[static_cast<size_t>(i)].file = files[static_cast<size_t>(i)];
    g_skeleton = skeleton;
    g_next = 0;
    g_step = MakeStep::Write;
    const bool red = coop::config::ResolveEnum(::coop::config_registry::rows::skin_load_red) == "damaged";
    if (red) Fact("red: one byte of %s's triangle list is changed", g_skins[0].file.c_str());
    g_worker.thread = std::thread(&Work, SkinDir(), g_count, red);
}

Making SkinsTick() {
    if (g_finished) return Making::Stopped;
    if (g_next >= g_count) {
        JoinWorker();
        return Making::Done;
    }
    Skin& s = g_skins[static_cast<size_t>(g_next)];
    if (!s.done.load(std::memory_order_acquire)) return Making::Working;
    if (!s.why.empty()) {
        if (s.unread) Invalid("%s %s", s.file.c_str(), s.why.c_str());
        else Fail("%s %s", s.file.c_str(), s.why.c_str());
        return Making::Stopped;
    }
    const auto t0 = Clock::now();
    switch (g_step) {
    case MakeStep::Write:
        for (int i = 0; i < g_next; ++i)
            if (g_skins[static_cast<size_t>(i)].id == s.id) {
                Invalid("%s and %s are the same skin", g_skins[static_cast<size_t>(i)].file.c_str(), s.file.c_str());
                return Making::Stopped;
            }
        if (!WritePak(s)) {
            Invalid("the pak of %s could not be written", s.file.c_str());
            return Making::Stopped;
        }
        s.writeMs = Ms(t0);
        g_step = MakeStep::Mount;
        return Making::Working;
    case MakeStep::Mount:
        if (!MountSkin(s)) {
            Fail("%s: the pak did not mount", s.file.c_str());
            return Making::Stopped;
        }
        s.mountMs = Ms(t0);
        s.loadTicks = 0;
        g_step = MakeStep::Load;
        return Making::Working;
    case MakeStep::Load:
        ++s.loadTicks;
        if (!LoadMesh(s)) {
            if (s.loadTicks >= kLoadTicks) Fail("%s: the mesh did not load %d ticks after its mount", s.file.c_str(), kLoadTicks);
            return g_finished ? Making::Stopped : Making::Working;
        }
        s.loadMs = Ms(t0);
        g_step = MakeStep::Texture;
        return Making::Working;
    case MakeStep::Texture:
        if (!MakeTexture(s)) {
            Fail("%s: the picture made no texture", s.file.c_str());
            return Making::Stopped;
        }
        s.texMs = Ms(t0);
        Fact("made %s: read+check %.1f ms, build %.1f ms (both on the worker), write %.2f ms, mount %.2f ms, load %.2f ms on tick %d, "
             "texture %.2f ms, pak %zu bytes",
             s.file.c_str(), s.checkMs, s.buildMs, s.writeMs, s.mountMs, s.loadMs, s.loadTicks, s.texMs, s.pak.size());
        std::vector<uint8_t>().swap(s.pak);   // written: the drill keeps the picture alone, for the second mount
        ++g_next;
        g_step = MakeStep::Write;
        return Making::Working;
    }
    return Making::Working;
}

int SkinsCount() { return g_count; }

const char* SkinFile(int i) { return g_skins[static_cast<size_t>(i)].file.c_str(); }

bool SkinWear(void* body, int i, double& ms) {
    Skin& s = g_skins[static_cast<size_t>(i)];
    void* const mesh = s.mesh.Get();
    void* const tex = s.texture.Get();
    if (!body || !mesh || !tex) return false;
    void* const comps[2] = {Pup::GetMeshPlayerVisibleComponent(body), Pup::GetNativeBodyMeshComponent(body)};
    const auto t0 = Clock::now();
    bool ok = true;
    for (void* const comp : comps)
        if (!comp || !E::SetSkeletalMesh(comp, mesh)) ok = false;
    for (void* const comp : comps) {
        if (!comp) continue;
        E::SetComponentMaterial(comp, 0, nullptr);   // an earlier skin's instance would be reused with its own parent
        void* const mid = E::CreateDynamicMaterialInstance(comp, 0);
        if (!mid || !E::SetTextureParameterValue(mid, L"tex", tex)) ok = false;
    }
    ms = Ms(t0);
    for (void* const comp : comps)
        if (!comp || Pup::GetComponentSkeletalMeshAsset(comp) != mesh) ok = false;
    return ok;
}

void SkinsDropPins() {
    for (int i = 0; i < g_count; ++i) {
        g_skins[static_cast<size_t>(i)].meshPin.Release();
        g_skins[static_cast<size_t>(i)].texturePin.Release();
    }
}

void SkinsUnmountAll() {
    int refused = 0;
    for (int i = 0; i < g_count; ++i) {
        Skin& s = g_skins[static_cast<size_t>(i)];
        if (!s.mounted) continue;
        if (!PM::Unmount(s.pakPath.generic_wstring())) ++refused;
        s.mounted = false;
    }
    if (refused) Fact("unmount: %d pak(s) answered no", refused);
}

int SkinsListed() {
    std::vector<std::wstring> mounted;
    if (!PM::Mounted(mounted)) return -1;
    int n = 0;
    for (int i = 0; i < g_count; ++i) {
        const std::wstring name = g_skins[static_cast<size_t>(i)].pakPath.filename().wstring();
        if (name.empty()) continue;
        for (const std::wstring& entry : mounted) {
            if (entry.find(name) == std::wstring::npos) continue;
            ++n;
            break;
        }
    }
    return n;
}

int SkinsMeshesAlive() {
    int n = 0;
    for (int i = 0; i < g_count; ++i) n += g_skins[static_cast<size_t>(i)].mesh.Alive() ? 1 : 0;
    return n;
}

int SkinsTexturesAlive() {
    int n = 0;
    for (int i = 0; i < g_count; ++i) n += g_skins[static_cast<size_t>(i)].texture.Alive() ? 1 : 0;
    return n;
}

void* SkinMesh(int i) { return g_skins[static_cast<size_t>(i)].mesh.Get(); }

bool SkinRemount(std::string& why) {
    why.clear();
    Skin& s = g_skins[0];
    if (g_remountTicks < 0) {
        const auto t0 = Clock::now();
        const bool alive = s.mesh.Alive();
        if (!MountSkin(s)) {
            why = "the second mount answered no";
            return false;
        }
        Fact("second mount of %s: %.2f ms (its mesh object from before was %s)", s.file.c_str(), Ms(t0),
             alive ? "still alive" : "gone");
        g_remountTicks = 0;
        return false;
    }
    ++g_remountTicks;
    const auto t0 = Clock::now();
    if (!LoadMesh(s)) {
        if (g_remountTicks >= kLoadTicks) why = "the mesh did not load after the second mount";
        return false;
    }
    const double loadMs = Ms(t0);
    const auto t1 = Clock::now();
    if (!MakeTexture(s)) {
        why = "the picture made no texture after the second mount";
        return false;
    }
    Fact("second mount: the mesh loaded in %.2f ms on tick %d, the texture in %.2f ms", loadMs, g_remountTicks, Ms(t1));
    return true;
}

bool SkinUnmountFirst() {
    Skin& s = g_skins[0];
    if (!s.mounted) return false;
    s.mounted = false;
    return PM::Unmount(s.pakPath.generic_wstring());
}

void SkinsEnd() {
    JoinWorker();
    SkinsDropPins();
    SkinsUnmountAll();
    EmptyBuilt();
    for (Skin& s : g_skins) {
        s.done.store(false);
        s.why.clear();
        s.unread = false;
        s.id.clear();
        std::vector<uint8_t>().swap(s.pak);
        std::vector<uint8_t>().swap(s.picture);
        s.pakPath.clear();
        s.mesh.Reset();
        s.texture.Reset();
    }
    g_count = g_next = 0;
    g_remountTicks = -1;
}

}  // namespace detail

void OnBoot() {
    if (detail::ArmOf() != detail::Arm::Off) coop::dev::presented_frame::Need("frame_gaps/skin_load_drill");
}

void Tick(coop::net::Session& session) {
    using namespace detail;
    if (ArmOf() == Arm::Off || Finished()) return;
    StepsTick(session);
}

void OnDisconnect() {
    using namespace detail;
    if (ArmOf() == Arm::Off) return;
    Cleanup();
    StepsReset();
    g_finished = false;
}

}  // namespace coop::dev::skin_load_drill
