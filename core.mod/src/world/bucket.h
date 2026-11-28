#pragma once

#include <swan/swan.h>

namespace CoreMod {

void registerEmptyBucket(Swan::Mod &mod);
void registerFluidBucket(Swan::Mod &mod, const char *fluid);

}
