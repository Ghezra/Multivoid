// coop/skin_file/skin_source.cpp -- see coop/skin_file/skin_source.h.

#include "coop/skin_file/skin_source.h"

#include "coop/player/file_skin_source.h"
#include "coop/player/local_body.h"
#include "coop/skin_file/skin_library.h"
#include "coop/skin_file/skin_maker.h"
#include "coop/skin_file/skin_worker.h"

#include <filesystem>

namespace coop::skin_file {
namespace {

std::string Title(const std::string& name) { return library::TitleOf(name); }
bool Held(const std::string& name) {
    library::State state{};
    std::filesystem::path file;
    return library::Find(name, state, file) && state == library::State::Ready;
}
coop::file_skins::Answer Ask(const std::string& name) { return maker::Ask(name); }
void Refresh() {
    maker::ForgetFailures();  // a failed skin is tried again after the folder is read
    library::Refresh(coop::local_body::LocalSkinName());
}
void Stop() { worker::Stop(); }

}  // namespace

void InstallSkinSource() { coop::file_skins::Install({&Title, &Held, &Ask, &Refresh, &Stop}); }

}  // namespace coop::skin_file
