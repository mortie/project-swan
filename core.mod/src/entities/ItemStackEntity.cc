#include "ItemStackEntity.h"
#include "core_mod.capnp.h"
#include "world/util.h"

namespace CoreMod {

static constexpr Swan::BasicPhysicsBody::Props PROPS = {
	.size = {0.5, 0.5},
	.mass = 80,
	.isSolid = false,
};
static constexpr float DESPAWN_TIME = 5 * 60;

ItemStackEntity::ItemStackEntity(Swan::Ctx &ctx):
	physicsBody_(PROPS)
{}

ItemStackEntity::ItemStackEntity(Swan::Ctx &ctx, Swan::Vec2 pos, Swan::ItemStack stack):
	ItemStackEntity(ctx)
{
	physicsBody_.body.pos = pos;
	physicsBody_.vel += Swan::Vec2{
		Swan::randfloat(-2.3, 2.3),
		Swan::randfloat(-2.3, -1.2),
	};
	stack_ = std::move(stack);
	updateLight(ctx);
	resolveSoak(ctx);
}

ItemStackEntity::ItemStackEntity(
	Swan::Ctx &ctx, Swan::Vec2 pos, Swan::Vec2 vel, Swan::ItemStack stack):
	ItemStackEntity(ctx)
{
	physicsBody_.body.pos = pos;
	physicsBody_.vel += vel;
	stack_ = std::move(stack);
	updateLight(ctx);
	resolveSoak(ctx);
}

void ItemStackEntity::draw(Swan::Ctx &ctx, Cygnet::Renderer &rnd)
{
	if (stack_.empty()) {
		return;
	}

	rnd.drawTile({
		Cygnet::Mat3gf{}
			.translate({0, item().yOffset})
			.scale({0.5, 0.5})
			.translate(physicsBody_.body.pos),
		item().id,
	});
}

void ItemStackEntity::update(Swan::Ctx &ctx, float dt)
{
	if (stack_.empty()) {
		ctx.plane.entities().despawn(ctx.plane.entities().current());
		return;
	}

	physicsBody_.standardForces();
	physicsBody_.update(ctx, dt);
}

void ItemStackEntity::tick(Swan::Ctx &ctx, float dt)
{
	if (stack_.empty()) {
		return;
	}

	lifetime_ += dt;
	if (lifetime_ >= DESPAWN_TIME) {
		ctx.plane.entities().despawn(ctx.plane.entities().current());
		return;
	}

	if (light_) {
		updateLight(ctx);
	}

	if (soak_) {
		auto fluid = ctx.plane.fluids().getAtPos(physicsBody_.body.pos);
		if (fluid.name == "core::water") {
			soak_->timer -= dt;
			if (soak_->timer <= 0) {
				ctx.plane.entities().despawn(ctx.plane.entities().current());
				for (int i = 0; i < soak_->output.count(); ++i) {
					auto vel = Swan::Vec2(
						Swan::randfloat(-1, 1),
						Swan::randfloat(-0.5, -0.2));
					Swan::ItemStack stack(soak_->output.item(), 1);
					ctx.plane.entities().spawn<ItemStackEntity>(
						physicsBody_.body.pos, vel, stack);
				}
			}
		}
	}
}

void ItemStackEntity::onDespawn(Swan::Ctx &ctx)
{
	if (light_) {
		ctx.plane.lights().removeLight(light_->pos, light_->level);
	}
}

void ItemStackEntity::drawDebug(Swan::Ctx &ctx)
{
	if (stack_.empty()) {
		return;
	}

	ImGui::Text("Item: %s", item().name.c_str());
	ImGui::Text("Item ID: %d", item().id);
	if (stack().hasAttrs()) {
		ImGui::Text("Attrs:");
		std::string out;
		for (auto &[k, v]: *stack().attrsPtr()) {
			ImGui::Text("* %s: %s", k.c_str(), v.data());
		}
	} else {
		ImGui::Text("No attrs.");
	}
}

void ItemStackEntity::serialize(Swan::Ctx &ctx, capnp::MessageBuilder &mb)
{
	auto w = mb.initRoot<proto::ItemStackEntity>();
	physicsBody_.serialize(w.initBody());
	w.setLifetime(lifetime_);
	stack_.serialize(w.initStack());

	if (soak_) {
		w.setSoakTimer(soak_->timer);
	}
}

void ItemStackEntity::deserialize(Swan::Ctx &ctx, capnp::MessageReader &mr)
{
	auto r = mr.getRoot<proto::ItemStackEntity>();
	physicsBody_.deserialize(r.getBody());
	lifetime_ = r.getLifetime();
	stack_.deserialize(ctx, r.getStack());
	updateLight(ctx);
	resolveSoak(ctx);

	if (soak_) {
		soak_->timer = r.getSoakTimer();
	}
}

void ItemStackEntity::updateLight(Swan::Ctx &ctx)
{
	if (light_ && item().lightLevel <= 0) {
		ctx.plane.lights().removeLight(light_->pos, light_->level);
		light_.reset();
		return;
	}

	Swan::TilePos pos = physicsBody_.body.center().as<int>();
	if (!light_ && item().lightLevel > 0) {
		float level = item().lightLevel / 2;
		ctx.plane.lights().addLight(pos, level);
		light_ = Light {
			.pos = pos,
			.level = level,
		};
		return;
	}

	if (light_ && light_->pos != pos) {
		ctx.plane.lights().removeLight(light_->pos, light_->level);
		ctx.plane.lights().addLight(pos, light_->level);
		light_->pos = pos;
		return;
	}
}

void ItemStackEntity::resolveSoak(Swan::Ctx &ctx)
{
	for (auto &recipe: ctx.world.getRecipes("core::soaking")) {
		if (recipe.inputs.size() != 1) {
			continue;
		}

		if (recipe.inputs[0].item() != stack_.item()) {
			continue;
		}

		soak_ = std::make_unique<Soak>();
		soak_->output = recipe.output;
		soak_->timer = 10;
		break;
	}
}

}
