// coop/player/file_skin_source.cpp -- see coop/player/file_skin_source.h.

#include "coop/player/file_skin_source.h"

#include <atomic>

namespace coop::file_skins {
namespace {

Source g_source;                                  // written once, before g_installed publishes it
std::atomic<const Source*> g_installed{nullptr};

const Source* Installed() { return g_installed.load(std::memory_order_acquire); }

}  // namespace

void Install(const Source& source) {
    g_source = source;
    g_installed.store(&g_source, std::memory_order_release);
}

std::string TitleOf(const std::string& name) {
    const Source* const s = Installed();
    return s ? s->title(name) : std::string();
}

bool Held(const std::string& name) {
    const Source* const s = Installed();
    return s && s->held(name);
}

Answer Ask(const std::string& name) {
    const Source* const s = Installed();
    return s ? s->ask(name) : Answer{};
}

void Refresh() {
    if (const Source* const s = Installed()) s->refresh();
}

void Stop() {
    if (const Source* const s = Installed()) s->stop();
}

}  // namespace coop::file_skins
