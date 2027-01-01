#pragma once

#include <swan/swan.h>

namespace CoreMod {

class BonfireTileEntity final: public Swan::Entity,
	public Swan::TileEntityTrait {
public:
	BonfireTileEntity(Swan::Ctx &)
	{}

	enum class CrucibleKind {
		EMPTY = 0,
		WATER = 1,
		PULP = 2,
	};

	Swan::TileEntity &get(TileEntityTrait::Tag) override
	{
		return tileEntity_;
	}

	void update(Swan::Ctx &ctx, float dt) override;
	void tick(Swan::Ctx &ctx, float dt) override;

	void tickBonfire(Swan::Ctx &ctx, float dt);
	void tickCrucible(Swan::Ctx &ctx, float dt);

	void serialize(Swan::Ctx &ctx, capnp::MessageBuilder &mb) override;
	void deserialize(Swan::Ctx &ctx, capnp::MessageReader &mr) override;

	void onDespawn(Swan::Ctx &ctx) override { dropCrucible(ctx); }

	void activateCrucible(Swan::Ctx &ctx, Swan::ItemStack &stack);
	void dropCrucible(Swan::Ctx &ctx);
	void evacuateCrucible(Swan::Ctx &ctx);

	void setCrucibleKind(CrucibleKind kind, int fill = 0)
	{
		crucible_.kind = kind;
		crucible_.fill = fill;
	}

	int getCrucibleFill() { return crucible_.fill; }

private:
	struct OngoingBurn {
		std::vector<Swan::EntityRef> inputs;
		Swan::ItemStack output;
		float timer;
	};

	struct Crucible {
		struct Progress {
			float timer;
			Swan::ItemStack output;
		};

		CrucibleKind kind = CrucibleKind::EMPTY;
		int fill = 0;
		std::vector<Swan::Item *> items;
		std::unordered_map<Swan::Item *, int> itemCounts;
		std::optional<Progress> progress;
	};

	Swan::TileEntity tileEntity_ = {
		.keep = true,
	};
	std::vector<OngoingBurn> ongoing_;
	Crucible crucible_;
};

}
