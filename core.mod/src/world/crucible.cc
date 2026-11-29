#include "crucible.h"

#include "bucket.h"
#include "data/sounds.h"
#include <swan/swan.h>

namespace CoreMod {

static constexpr int CAPACITY = 8;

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
	Swan::Tile::ID filledCrucibleBaseID = 0;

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
			Swan::Item &crucibleItem = ctx.world.getItem(Swan::cat(fluid.name, "-crucible"));
			if (crucibleItem.id == Swan::WorldData::INVALID_TILE_ID) {
				continue;
			}

			collectedCount = 1;
			collectedFluidID = fluid.id;
			filledCrucibleBaseID = crucibleItem.id;
			grid[index] = Swan::WorldData::AIR_FLUID_ID;
		}
	}
done:

	if (collectedCount == 0) {
		return false;
	}

	Swan::Item *item = &ctx.world.getItemByID(filledCrucibleBaseID);
	ctx.plane.fluids().setGridInTile(meta.cursor, grid.data());

	if (meta.stack.count() == 1) {
		meta.stack = {item, 1};
		meta.stack.setAttrInt("fill", collectedCount);
	} else {
		meta.stack.take(1);
		Swan::ItemStack stack(item, 1);
		stack.setAttrInt("fill", collectedCount);
		inventory->insert(std::move(stack));
	}

	ctx.game.playSound(sounds::misc__splashShort, meta.cursor);
	return true;
}

void registerCrucible(Swan::Mod &mod)
{
	mod.registerItem({
		.name = "unfired-crucible",
		.image = "core::items/crucible/unfried",
	});
	mod.registerItem({
		.name = "crucible",
		.image = "core::items/crucible/empty",
		.onActivate = onActivateEmpty,
	});
}

static bool onActivateNonEmpty(Swan::Ctx &ctx, Swan::Item::ActivateMeta meta)
{
	auto fill = meta.stack.attrInt("fill");
	if (!fill) {
		return false;
	}

	auto *item = meta.stack.item();
	auto traits = dynamic_cast<FilledBucketTraits *>(item->traits.get());
	meta.stack.take(meta.stack.count());
	meta.stack.insert({
		&ctx.world.getItem("core::crucible"),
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

void registerCrucibleFluid(Swan::Mod &mod, const char *fluid)
{
	mod.registerItem({
		.name = Swan::cat(fluid, "-crucible"),
		.image = Swan::cat("core::items/crucible/", fluid),
		.onActivate = onActivateNonEmpty,
		.traits = std::make_unique<FilledBucketTraits>(fluid),
	});
}

}
