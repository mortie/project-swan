#include "tree.h"
#include "swan/Tool.h"
#include "world/seeds.h"
#include "world/util.h"
#include "data/tiles.h"
#include "worldgen/prefabs/TreeCrown.h"

#include <queue>
#include <string>

namespace CoreMod {

void breakTreeLeavesIfFloating(Swan::Ctx &ctx, Swan::TilePos pos)
{
	/*
	 * This algorithm implements a kind of search algorithm,
	 * where connected leaves are searched until a trunk is found.
	 * If no trunk is found, the leaf breaks.
	 */

	struct SearchTile {
		Swan::TilePos pos;
		int dist;
	};

	bool foundTrunk = false;
	std::unordered_set<Swan::TilePos> searched;
	std::queue<SearchTile> queue;

	auto searchStep = [&](SearchTile searchTile) {
		if (searchTile.dist > 5 || searched.contains(searchTile.pos)) {
			return;
		}

		searched.insert(searchTile.pos);

		// If this is a trunk, we've found our trunk!
		auto &tile = ctx.plane.tiles().get(searchTile.pos);
		if (dynamic_cast<TreeTrunkTrait *>(tile.more->traits.get())) {
			foundTrunk = true;
		}

		// If it's leaves, continue our search
		else if (dynamic_cast<TreeLeavesTrait *>(tile.more->traits.get())) {
			queue.push({searchTile.pos.add(-1, 0), searchTile.dist + 1});
			queue.push({searchTile.pos.add(1, 0), searchTile.dist + 1});
			queue.push({searchTile.pos.add(0, 1), searchTile.dist + 1});
			queue.push({searchTile.pos.add(0, -1), searchTile.dist + 1});
		}
	};

	searchStep({pos, 0});
	while (!queue.empty() && !foundTrunk) {
		if (foundTrunk) {
			return;
		}

		auto searchTile = queue.front();
		queue.pop();
		searchStep(searchTile);
	}

	if (!foundTrunk) {
		breakTileAndDropItem(ctx, pos);
	}
}

static void spawnTree(Swan::Ctx &ctx, Swan::TilePos pos)
{
	auto &planeTiles = ctx.plane.tiles();

	int height = 3 + Swan::random() % 5;
	for (int y = 0; y < height; ++y) {
		auto rp = pos.add(0, -y);
		if (y == 0) {
			planeTiles.setID(rp, tiles::tree__base);
		} else {
			planeTiles.setID(rp, tiles::tree__stem);
		}
	}

	int r = Swan::random() % TreeCrown::variants.size();
	const Prefab *crown = TreeCrown::variants[r];
	auto crownPos = pos.add(-crown->width / 2, -height - crown->height + 1);
	for (int y = 0; y < crown->height; ++y) {
		const Swan::Tile::ID *const *row = &crown->tiles[y * crown->width];
		for (int x = 0; x < crown->width; ++x) {
			planeTiles.setIDWithoutUpdate(crownPos.add(x, y), *row[x]);
		}
	}
}

static bool canSpawnTree(Swan::Ctx &ctx, Swan::TilePos pos)
{
	auto &planeTiles = ctx.plane.tiles();
	for (int y = 3; y < 8; ++y) {
		for (int x = -3; x <= 3; ++x) {
			auto rp = pos.add(x, -y);
			if (planeTiles.getID(rp) != Swan::WorldData::AIR_TILE_ID) {
				return false;
			}
		}
	}

	return true;
}

static void onSeedlingTileUpdate(Swan::Ctx &ctx, Swan::TilePos pos)
{
	auto &below = ctx.plane.tiles().get(pos.add(0, 1));
	if (!below.isSupportV()) {
		ctx.plane.tiles().setID(pos, Swan::WorldData::AIR_TILE_ID);
		return;
	}

	Swan::Tile::ID sequence[] = {
		tiles::treeSeedling,
		tiles::treeSeedling__1,
		tiles::treeSeedling__2,
		tiles::treeSeedling__3,
		tiles::treeSapling,
	};

	auto next = [&](Swan::Tile::ID id) {
		for (size_t i = 0; i < sizeof(sequence) / sizeof(*sequence) - 1; ++i) {
			if (id == sequence[i]) {
				return sequence[i + 1];
			}
		}

		return Swan::WorldData::AIR_TILE_ID;
	};

	auto prev = [&](Swan::Tile::ID id) {
		for (size_t i = 1; i < sizeof(sequence) / sizeof(*sequence); ++i) {
			if (id == sequence[i]) {
				return sequence[i - 1];
			}
		}

		return Swan::WorldData::AIR_TILE_ID;
	};

	auto tileID = ctx.plane.tiles().getID(pos);
	if (tileID == tiles::treeSapling) {
		if (Swan::random() % 8 == 0) {
			if (canSpawnTree(ctx, pos)) {
				spawnTree(ctx, pos);
			} else {
				ctx.plane.tiles().setID(pos, prev(tileID));
			}
		}
	} else if (Swan::random() % 8 > 3) {
		if (canSpawnTree(ctx, pos)) {
			ctx.plane.tiles().setID(pos, next(tileID));
		} else {
			ctx.plane.tiles().setID(pos, prev(tileID));
		}
		return;
	}
}

void registerTree(Swan::Mod &mod)
{
	auto treeTrunkTrait = std::make_shared<TreeTrunkTrait>();
	auto treeLeavesTrait = std::make_shared<TreeLeavesTrait>();

	mod.registerItem({
		.name = "wood",
		.image = "core::tiles/flora/tree@11",
	});

	for (auto base: {"tree", "pine"}) {
		std::pair<const char *, int> treeSpecs[] = {
			{"base", 10},
			{"stem", 11},
			{"cross", 4},
			{"top", 1},
			{"center", 7},
		};
		for (auto [name, image]: treeSpecs) {
			mod.registerTile({
				.name = Swan::cat(base, "::", name),
				.image = Swan::cat("core::tiles/flora/", base, "@", image),
				.isSolid = false,
				.isSupportV = std::string_view(name) != "top",
				.isSupportH = false,
				.breakableBy = Swan::Tool::AXE,
				.droppedItem = "core::wood",
				.onSpawn = denyIfFloating,
				.onTileUpdate = breakIfFloating,
				.traits = treeTrunkTrait,
			});
		}

		std::pair<const char *, int> leavesSpecs[] = {
			{"leaves", 9},
			{"leaves::left", 0},
			{"leaves::right", 2},
			{"branch::left", 6},
			{"branch::right", 8},
			{"stub::left", 3},
			{"stub::right", 5},
		};
		for (auto [name, image]: leavesSpecs) {
			mod.registerTile({
				.name = Swan::cat(base, "::", name),
				.image = Swan::cat("core::tiles/flora/", base, "@", image),
				.isSolid = false,
				.breakableBy = Swan::Tool::HAND,
				.stepSound = "core::step/grass",
				.placeSound = "core::place/leaves",
				.onBreak = +[](Swan::Ctx &ctx, Swan::TilePos pos) {
					dropRandomItemCount<"core::stick">(ctx, pos);
					spawnTreeSeed(ctx, pos);
				},
				.onTileUpdate = breakTreeLeavesIfFloating,
				.traits = treeLeavesTrait,
			});
		}
	}

	for (int i = 0; i < 4; ++i) {
		std::string name = "tree-seedling";
		if (i > 0) {
			name += "::";
			name += std::to_string(i);
		}

		mod.registerTile({
			.name = std::move(name),
			.image = Swan::cat("core::tiles/flora/tree-seedling@", i),
			.isSolid = false,
			.breakableBy = Swan::Tool::HAND,
			.onTileUpdate = breakIfFloating,
			.onWorldTick = onSeedlingTileUpdate,
		});
	}

	mod.registerTile({
		.name = "tree-sapling",
		.image = "core::tiles/flora/tree-seedling@4",
		.isSolid = false,
		.breakableBy = Swan::Tool::HAND,
		.droppedItem = "core::tree-sapling",
		.onSpawn = +[](Swan::Ctx &ctx, Swan::TilePos pos) {
			auto bottom = ctx.plane.tiles().getID(pos.add(0, 1));
			if (bottom == tiles::dirt || bottom == tiles::grass) {
				return true;
			}
			return false;
		},
		.onTileUpdate = breakIfFloating,
		.onWorldTick = onSeedlingTileUpdate,
	});
}

}
