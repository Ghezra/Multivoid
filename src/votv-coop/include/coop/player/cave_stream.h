// The streamed cave belongs to the world. A local visit may start and end while it is resident.
#pragma once

#include "ue_wrap/core/types.h"

namespace coop::cave_stream {

enum class Phase { Empty, Loading, Showing, Ready, Removing, Failed };
enum class Event { Hidden, Pawn, Script, Generator, Shown, Removed, Failure, Closing };
using Observer = void (*)(Event);

void Install();
bool Open(void* context, bool copy = false);
void Tick();
void Close();
Phase State();
void* Level();
void* Master();
void* Script();
ue_wrap::FVector Start();
bool Owns(void* actor);
void Adopt(void* actor);
bool IsCopy();
void Observe(Observer observer);
bool Drill(const char* name);
bool Red(const char* guard);

}  // namespace coop::cave_stream
