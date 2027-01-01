#include "bonfire.h"

#include "util.h"
#include "tileentities/BonfireTileEntity.h"
#include "data/tiles.h"

namespace CoreMod {

static bool onActivateCrucibled(Swan::Ctx &ctx, Swan::TilePos pos, Swan::Tile::ActivateMeta meta)
{
	if (meta.stack.empty()) {
		ctx.game.playSound(ctx.world.getSound("@::thud"));
		ctx.plane.tiles().setID(pos, tiles::bonfire__lit);
		auto ent = ctx.plane.entities().getTileEntity(pos).as<BonfireTileEntity>();
		if (ent) {
			ent->dropCrucible(ctx);
		}

		return true;
	}

	auto ent = ctx.plane.entities().getTileEntity(pos).as<BonfireTileEntity>();
	if (!ent) {
		return false;
	}

	ent->activateCrucible(ctx, meta.stack);
	return true;
}

void registerBonfire(Swan::Mod &mod)
{
	mod.registerEntity<BonfireTileEntity>("tile::bonfire");

	mod.registerTile({
		.name = "bonfire",
		.image = "core::tiles/bonfire::unlit",
		.isSolid = false,
		.breakableBy = Swan::Tool::HAND,
		.droppedItem = "core::bonfire",
		.onSpawn = [](Swan::Ctx &ctx, Swan::TilePos pos) {
			if (!denyIfFloating(ctx, pos)) {
				return false;
			}

			ctx.plane.tiles().setID(pos, tiles::bonfire__lit);
			return true;
		},
	});

	mod.registerTile({
		.name = "bonfire::lit",
		.image = "core::tiles/bonfire::lit",
		.isSolid = false,
		.lightLevel = 0.1,
		.temperature = 1,
		.breakableBy = Swan::Tool::HAND,
		.droppedItem = "core::bonfire",
		.tileEntity = "core::tile::bonfire",
		.onTileUpdate = fallIfFloating,
		.onActivate = [](Swan::Ctx &ctx, Swan::TilePos pos, Swan::Tile::ActivateMeta meta) {
			if (meta.stack.empty()) {
				return false;
			}

			std::string_view itemName = meta.stack.item()->name;

			if (itemName == "core::crucible") {
				meta.stack.take(1);
				ctx.plane.tiles().setID(pos, tiles::bonfire__crucibled);
				ctx.game.playSound(ctx.world.getSound("@::thud"));

				if (auto *ent = ctx.plane.entities().getTileEntity(pos).as<BonfireTileEntity>()) {
					ent->setCrucibleKind(BonfireTileEntity::CrucibleKind::EMPTY);
				}

				return true;
			}

			if (itemName == "core::water-crucible" || itemName == "core::pulp-crucible") {
				auto stack = meta.stack.take(1);
				auto fill = stack.attrInt("fill").value_or(1);
				ctx.game.playSound(ctx.world.getSound("@::thud"));

				auto crucibleKind = BonfireTileEntity::CrucibleKind::EMPTY;
				if (itemName == "core::water-crucible") {
					crucibleKind = BonfireTileEntity::CrucibleKind::WATER;
					ctx.plane.tiles().setID(pos, tiles::bonfire__waterCrucibled);
				} else if (itemName == "core::pulp-crucible") {
					crucibleKind = BonfireTileEntity::CrucibleKind::PULP;
					ctx.plane.tiles().setID(pos, tiles::bonfire__pulpCrucibled);
				} else {
					return false;
				}

				if (auto *ent = ctx.plane.entities().getTileEntity(pos).as<BonfireTileEntity>()) {
					ent->setCrucibleKind(crucibleKind, fill);
				}

				return true;
			}

			return false;
		},
		.onWorldTick = breakIfInFluid,
	});

	mod.registerTile({
		.name = "bonfire::crucibled",
		.image = "core::tiles/bonfire::crucibled",
		.isSolid = false,
		.lightLevel = 0.1,
		.temperature = 1,
		.breakableBy = Swan::Tool::HAND,
		.droppedItem = "core::bonfire",
		.tileEntity = "core::tile::bonfire",
		.onTileUpdate = fallIfFloating,
		.onActivate = onActivateCrucibled,
		.onWorldTick = breakIfInFluid,
	});

	mod.registerTile({
		.name = "bonfire::water-crucibled",
		.image = "core::tiles/bonfire::water-crucibled",
		.isSolid = false,
		.lightLevel = 0.1,
		.temperature = 1,
		.breakableBy = Swan::Tool::HAND,
		.droppedItem = "core::bonfire",
		.tileEntity = "core::tile::bonfire",
		.onTileUpdate = fallIfFloating,
		.onActivate = onActivateCrucibled,
		.onWorldTick = breakIfInFluid,
	});

	mod.registerTile({
		.name = "bonfire::pulp-crucibled",
		.image = "core::tiles/bonfire::pulp-crucibled",
		.isSolid = false,
		.lightLevel = 0.1,
		.temperature = 1,
		.breakableBy = Swan::Tool::HAND,
		.droppedItem = "core::bonfire",
		.tileEntity = "core::tile::bonfire",
		.onTileUpdate = fallIfFloating,
		.onActivate = onActivateCrucibled,
		.onWorldTick = breakIfInFluid,
	});
}

}
