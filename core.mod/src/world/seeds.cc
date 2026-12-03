#include "world/seeds.h"
#include <swan/swan.h>

#include "core_mod.capnp.h"
#include "data/tiles.h"

namespace CoreMod {

template<typename Spec>
class SeedEntity final: public Swan::Entity {
public:
	static constexpr float TIMER = 4 * 60;
	static constexpr float TIMER_VARIANCE = 4 * 60;
	static constexpr float DEATH_TIME = 15;

	SeedEntity(Swan::Ctx &ctx) {}
	SeedEntity(Swan::Ctx &ctx, Swan::TilePos pos)
	{
		pos_ = pos;
		timer_ = Swan::randfloat(TIMER, TIMER + TIMER_VARIANCE);
	}

	void draw(Swan::Ctx &ctx, Cygnet::Renderer &rnd) override
	{
		if (!ctx.game.debug_.drawCollisionBoxes) {
			return;
		}

		rnd.drawRect({
			.pos = Swan::tileCenter(pos_).add(-0.05, -0.05),
			.size = {0.1, 0.1},
			.fill = {0.5, 0.5, 0.5},
		});

		char buf[8];
		snprintf(buf, sizeof(buf), "%d", int(timer_));
		auto &segment = rnd.drawText({
			.textCache = ctx.game.smallFont_,
			.pos = Swan::tileCenter(pos_).add(0, 0.05),
			.text = buf,
			.scale = 0.3,
		});
		segment.drawText.pos.x -= (segment.size.x * 0.3) / 2;
	}

	void tick(Swan::Ctx &ctx, float dt) override
	{
		timer_ -= dt;

		auto &bottom = ctx.plane.tiles().get(pos_.add(0, 1));
		auto &self = ctx.plane.tiles().get(pos_);

		bool hasSuitableFloor = false;
		for (auto &floor: Spec::floor) {
			if (bottom.id == floor) {
				hasSuitableFloor = true;
				break;
			}
		}

		// Spawn grass when the timer runs out
		if (timer_ <= 0) {
			ctx.plane.entities().despawn(ctx.plane.entities().current());

			if (self.id != Swan::WorldData::AIR_TILE_ID || !hasSuitableFloor) {
				return;
			}

			ctx.plane.tiles().setID(pos_, Spec::spawn);
			if (Spec::spawnBottom) {
				ctx.plane.tiles().setID(pos_.add(0, 1), *Spec::spawnBottom);
			}

			return;
		}

		// Move the seed out of non-air tiles if possible
		if (self.id != Swan::WorldData::AIR_TILE_ID) {
			hasSuitableFloor = false;
			int r = Swan::random() & 3;
			Swan::Vec2i dir;
			switch (r) {
			case 0: dir = {-1, 0}; break;
			case 1: dir = {1, 0}; break;
			default: dir = {0, -1}; break;
			}

			auto pos = pos_ + dir;
			if (!ctx.plane.tiles().get(pos).isSolid()) {
				pos_ = pos;
			}
		}

		// Move down if floating
		if (!bottom.isSolid()) {
			hasSuitableFloor = false;
			int r = Swan::random() & 3;
			Swan::Vec2i dir;
			switch (r) {
				case 0: dir = {-1, 0}; break;
				case 1: dir = {1, 0}; break;
				default: dir = {0, 1}; break;
			}

			auto pos = pos_ + dir;
			if (!ctx.plane.tiles().get(pos).isSolid()) {
				pos_ = pos;
			}
		}

		// Die after some time on non-grass/dirt
		if (hasSuitableFloor && dying_ > 0) {
			dying_ -= dt;
		} else if (!hasSuitableFloor) {
			dying_ += dt;
			if (dying_ >= DEATH_TIME) {
				ctx.plane.entities().despawn(ctx.plane.entities().current());
				return;
			}
		}
	}

	void serialize(Swan::Ctx &ctx, capnp::MessageBuilder &mb) override
	{
		auto w = mb.initRoot<proto::SeedEntity>();
		auto pos = w.initPos();
		pos.setX(pos_.x);
		pos.setY(pos_.y);
		w.setTimer(timer_);
		w.setDying(dying_);
	}

	void deserialize(Swan::Ctx &ctx, capnp::MessageReader &mr) override
	{
		auto r = mr.getRoot<proto::SeedEntity>();
		pos_.x = r.getPos().getX();
		pos_.y = r.getPos().getY();
		timer_ = r.getTimer();
		dying_ = r.getDying();
	}

	// Seed entities only need to do something on the server side.
	bool hasUpdated() override
	{ return false; }
	void deserializeUpdates(Swan::Ctx &ctx, capnp::MessageReader &mr) override
	{}
	void serializeUpdates(Swan::Ctx &ctx, capnp::MessageBuilder &mb) override
	{}


private:
	float timer_ = 0;
	float dying_ = 0;
	Swan::TilePos pos_;
};

struct GrassSeedEntitySpec {
	static constexpr Swan::Tile::ID &spawn = tiles::tallGrass;
	static constexpr Swan::Tile::ID *spawnBottom = &tiles::grass;
	static constexpr std::array<std::reference_wrapper<Swan::Tile::ID>, 2> floor = {
		tiles::grass,
		tiles::dirt,
	};
};
using GrassSeedEntity = SeedEntity<GrassSeedEntitySpec>;

struct ScorchbloomSeedEntitySpec {
	static constexpr Swan::Tile::ID &spawn = tiles::scorchbloom;
	static constexpr Swan::Tile::ID *spawnBottom = nullptr;;
	static constexpr std::array<std::reference_wrapper<Swan::Tile::ID>, 1> floor = {
		tiles::snow,
	};
};
using scorchbloomSeedEntity = SeedEntity<ScorchbloomSeedEntitySpec>;

struct TreeSeedEntitySpec {
	static constexpr Swan::Tile::ID &spawn = tiles::treeSeedling__0;
	static constexpr Swan::Tile::ID *spawnBottom = &tiles::grass;
	static constexpr std::array<std::reference_wrapper<Swan::Tile::ID>, 2> floor = {
		tiles::grass,
		tiles::dirt,
	};
};
using TreeSeedEntity = SeedEntity<TreeSeedEntitySpec>;

void registerSeedEntities(Swan::Mod &mod)
{
	mod.registerEntity<GrassSeedEntity>("grass-seed");
	mod.registerEntity<scorchbloomSeedEntity>("scorchbloom-seed");
	mod.registerEntity<TreeSeedEntity>("tree-seed");
}

void spawnGrassSeed(Swan::Ctx &ctx, Swan::TilePos pos)
{
	ctx.plane.entities().spawn<GrassSeedEntity>(pos);
}

void spawnScorchbloomSeed(Swan::Ctx &ctx, Swan::TilePos pos)
{
	ctx.plane.entities().spawn<scorchbloomSeedEntity>(pos);
}

void spawnTreeSeed(Swan::Ctx &ctx, Swan::TilePos pos)
{
	ctx.plane.entities().spawn<TreeSeedEntity>(pos);
}

}
