#pragma once

#include <swan/swan.h>

#include "core_mod.capnp.h"

namespace CoreMod {

class ItemPipeTileEntity final: public Swan::Entity,
	public Swan::TileEntityTrait,
	public Swan::InventoryTrait {
public:
	ItemPipeTileEntity(Swan::Ctx &ctx)
	{}

	Swan::TileEntity &get(TileEntityTrait::Tag) override
	{
		return tileEntity_;
	}

	Swan::Inventory &get(InventoryTrait::Tag) override
	{
		return inbox_;
	}

	void draw(Swan::Ctx &ctx, Cygnet::Renderer &rnd) override;
	void tick(Swan::Ctx &ctx, float dt) override;
	void tick2(Swan::Ctx &ctx, float dt) override;

	void onDespawn(Swan::Ctx &ctx) override;

	void serialize(Swan::Ctx &ctx, capnp::MessageBuilder &mb) override;
	void deserialize(Swan::Ctx &ctx, capnp::MessageReader &mr) override;

private:
	struct MovingItem {
		Swan::ItemStack stack;
		Swan::Direction from;
		Swan::Direction to;
		int timer = 0;
	};

	struct InboxItem {
		Swan::ItemStack stack;
		Swan::Direction from;
	};

	class Inbox final: public Swan::Inventory {
	public:
		Swan::ItemStack take(int slot) override
		{
			return {};
		}

		Swan::ItemStack set(int slot, Swan::ItemStack stack) override
		{
			return stack;
		}

		Swan::ItemStack insertInto(Swan::ItemStack stack, int from, int to) override;
		Swan::ItemStack insertSided(
			Swan::Direction dir, Swan::ItemStack stack) override;

		std::span<const Swan::ItemStack> content() const override
		{
			return {};
		}

		std::optional<InboxItem> content_;
	};

	void moveItemOut(Swan::Ctx &ctx, size_t index);

	Swan::TileEntity tileEntity_;
	Inbox inbox_;
	std::vector<MovingItem> content_;
};

}
