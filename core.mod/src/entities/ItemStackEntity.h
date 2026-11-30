#pragma once

#include <memory>
#include <swan/swan.h>

#include "core_mod.capnp.h"

namespace CoreMod {

class ItemStackEntity final: public Swan::Entity,
	public Swan::PhysicsBodyTrait {
public:
	ItemStackEntity(Swan::Ctx &ctx);
	ItemStackEntity(Swan::Ctx &ctx, Swan::Vec2 pos, Swan::ItemStack stack);
	ItemStackEntity(Swan::Ctx &ctx, Swan::Vec2 pos, Swan::Vec2 vel, Swan::ItemStack stack);

	ItemStackEntity(Swan::Ctx &ctx, Swan::Vec2 pos, Swan::Item &item):
		ItemStackEntity(ctx, pos, Swan::ItemStack{&item, 1})
	{}

	Swan::Body &get(BodyTrait::Tag) override
	{
		return physicsBody_.body;
	}

	Swan::PhysicsBody &get(PhysicsBodyTrait::Tag) override
	{
		return physicsBody_;
	}

	void draw(Swan::Ctx &ctx, Cygnet::Renderer &rnd) override;
	void update(Swan::Ctx &ctx, float dt) override;
	void tick(Swan::Ctx &ctx, float dt) override;
	void onDespawn(Swan::Ctx &ctx) override;
	void drawDebug(Swan::Ctx &ctx) override;

	void serialize(Swan::Ctx &ctx, capnp::MessageBuilder &mb) override;
	void deserialize(Swan::Ctx &ctx, capnp::MessageReader &mr) override;

	bool hasUpdated() override
	{
		return (
			!physicsBody_.onGround ||
			physicsBody_.vel.squareLength() > 0.01 * 0.01);
	}

	Swan::ItemStack &stack() { return stack_; }
	Swan::Item &item() { return *stack_.item(); }

	float lifetime_ = 0;

private:
	struct Light {
		Swan::TilePos pos;
		float level;

		friend bool operator==(const Light &a, const Light &b)
		{
			return a.pos == b.pos && a.level == b.level;
		}
	};

	struct Soak {
		Swan::ItemStack output;
		float timer = 0;
	};

	void updateLight(Swan::Ctx &ctx);
	void resolveSoak(Swan::Ctx &ctx);

	Swan::ItemStack stack_;
	Swan::BasicPhysicsBody physicsBody_;
	std::optional<Light> light_;
	std::unique_ptr<Soak> soak_;
};

}
