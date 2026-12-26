// coop/skin_file/skin_maker.h -- a skin file made into the mesh and the picture a body wears.
//
// An Ask answers from memory: a skin already made and still alive, or a failure kept, or else it queues the skin and says
// Making. Tick makes the queued ones, one skin at a time and one step a tick: once a process the game's skeleton is read
// off Dr. Kel's own mesh; the file is read, checked and built into a pak on coop/skin_file/skin_worker, the pak written
// to ModDataDir()/skins/built/<process id>; then the game thread mounts it, loads the mesh, unmounts and deletes it, and
// makes the picture's texture. The last four skins made or asked for are kept from collection; a body keeps the one it
// wears, and a collected one is made again at its next ask. A failure is kept until the folder is read again, and one of
// the skeleton until the world changes too.

#pragma once

#include "coop/player/file_skin_source.h"

#include <string>

namespace coop::skin_file::maker {

// Whether the skin `name` can be worn now, with its mesh and picture when it can. Game thread.
coop::file_skins::Answer Ask(const std::string& name);

// The frame tail, in every world: the queued skins made. Nothing is done while none is queued. Game thread.
void Tick();

// Whether a skin is queued or being made. Game thread.
bool Busy();

// The kept failures are let go: the skin folder is being read again. Game thread.
void ForgetFailures();

}  // namespace coop::skin_file::maker
