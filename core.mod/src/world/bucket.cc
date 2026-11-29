#include "data/sounds.h"
#include "swan/constants.h"
#include <swan/swan.h>

namespace CoreMod {

static constexpr int CAPACITY = 12;

static bool onActivateEmpty(Swan::Ctx &ctx, Swan::Item::ActivateMeta meta)
{
	auto inventory = meta.activator.trait<Swan::InventoryTrait>();
	if (!inventory) {
		return false;
	}

	// We need space for the fluid in the inventory
	if (meta.stack.count() > 1 && !inventory->hasFreeSlot()) {
		return false;
	}

	Swan::FluidInTile grid;
	ctx.plane.fluids().getGridInTile(meta.cursor, grid.data());

	std::array<int, Swan::FLUID_RESOLUTION> order;
	static_assert(Swan::FLUID_RESOLUTION == 4);
	if (Swan::random() % 2) {
		order = {1, 2, 0, 3};
	} else {
		order = {2, 1, 3, 0};
	}

	int collectedFluidID = -1;
	int collectedCount = 0;
	Swan::Tile::ID filledBucketBaseID = 0;

	for (int y = Swan::FLUID_RESOLUTION - 1; y >= 0; --y) {
		for (int x: order) {
			size_t index = y * Swan::FLUID_RESOLUTION + x;
			auto fluidID = grid[index] & Swan::FLUID_ID_MASK;
			bool ignore = (
				fluidID == Swan::WorldData::AIR_FLUID_ID ||
				fluidID == Swan::WorldData::SOLID_FLUID_ID ||
				fluidID == Swan::WorldData::INVALID_FLUID_ID);
			if (ignore) {
				continue;
			}

			// If we have already found a fluid, keep going with that fluid
			if (fluidID == collectedFluidID) {
				collectedCount +=1;
				grid[index] = Swan::WorldData::AIR_FLUID_ID;
				if (collectedCount >= CAPACITY) {
					goto done;
				}

				continue;
			} else if (collectedFluidID >= 0) {
				continue;
			}

			// Check if we can find a bucket for the given fluid
			Swan::Fluid &fluid = ctx.world.getFluidByID(fluidID);
			Swan::Item &bucketItem = ctx.world.getItem(Swan::cat(fluid.name, "-bucket::1"));
			if (bucketItem.id == Swan::WorldData::INVALID_TILE_ID) {
				continue;
			}

			collectedCount = 1;
			collectedFluidID = fluid.id;
			filledBucketBaseID = bucketItem.id;
			grid[index] = Swan::WorldData::AIR_FLUID_ID;
		}
	}
done:

	if (collectedCount == 0) {
		return false;
	}

	Swan::Item *item = &ctx.world.getItemByID(filledBucketBaseID + (collectedCount - 1));
	ctx.plane.fluids().setGridInTile(meta.cursor, grid.data());

	if (meta.stack.count() == 1) {
		meta.stack.remove(1);
		meta.stack.insert({item, 1});
	} else {
		meta.stack.remove(1);
		inventory->insert({item, 1});
	}

	ctx.game.playSound(sounds::misc__splashShort, meta.cursor);
	return true;
}

void registerEmptyBucket(Swan::Mod &mod)
{
	mod.registerItem({
		.name = "bucket",
		.image = "core::items/bucket/empty",
		.onActivate = onActivateEmpty,
	});
}

struct FilledBucketTraits: Swan::Item::Traits {
	FilledBucketTraits(const char *f): fluid(f) {}
	const char *fluid;
};

static bool onActivateNonEmpty(Swan::Ctx &ctx, Swan::Item::ActivateMeta meta, int fill)
{
	auto *item = meta.stack.item();
	auto traits = dynamic_cast<FilledBucketTraits *>(item->traits.get());
	meta.stack.remove(meta.stack.count());
	meta.stack.insert({
		&ctx.world.getItem("core::bucket"),
		1,
	});

	auto fluidID = ctx.world.getFluidID(Swan::cat("core::", traits->fluid));
	auto pos = meta.cursor.as<float>().add(0.5 - (1.0 / Swan::FLUID_RESOLUTION) / 2, 0.5);

	for (int i = 0; i < fill; ++i) {
		ctx.plane.fluids().spawnFluidParticle(
			pos.add(
				Swan::randfloat(-0.2, 0.2),
				Swan::randfloat(-0.1, 0.1)),
			fluidID);
	}

	ctx.game.playSound(sounds::misc__splashShort, meta.cursor);
	return true;
}

template<int N>
static void registerFluidBucketWithCount(Swan::Mod &mod, const char *fluid)
{
	mod.registerItem({
		.name = Swan::cat(fluid, "-bucket::", N),
		.image = Swan::cat("core::items/bucket/", fluid),
		.maxStack = 1,
		.onActivate = +[](Swan::Ctx &ctx, Swan::Item::ActivateMeta meta) {
			return onActivateNonEmpty(ctx, meta, N);
		},
		.traits = std::make_shared<FilledBucketTraits>(fluid),
	});

	if constexpr (N < CAPACITY) {
		registerFluidBucketWithCount<N + 1>(mod, fluid);
	}
}

void registerFluidBucket(Swan::Mod &mod, const char *fluid)
{
	registerFluidBucketWithCount<1>(mod, fluid);
}

}
