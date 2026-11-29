#pragma once

#include <swan/swan.h>

namespace CoreMod {

struct FilledBucketTraits: Swan::Item::Traits {
	FilledBucketTraits(const char *f): fluid(f) {}
	const char *fluid;
};

void registerBucket(Swan::Mod &mod);
void registerBucketFluid(Swan::Mod &mod, const char *fluid);

}
