#pragma once

#include "../common.h"
#include "../Fluid.h"
#include "../Clock.h"
#include "swan.capnp.h"
#include "swan/constants.h"

#include <cygnet/util.h>
#include <cstdint>
#include <unordered_set>
#include <vector>

namespace Cygnet {
class Renderer;
}

namespace Swan {

class WorldPlane;
using FluidInTile = std::array<Fluid::ID, FLUID_RESOLUTION * FLUID_RESOLUTION>;
constexpr Fluid::ID FLUID_ID_MASK = 0x3f;

class FluidSystemImpl {
public:
	FluidSystemImpl(WorldPlane &plane): plane_(plane) {}

	struct TickProgress {
		size_t updateIndex = 0;
	};

	/*
	 * Available to game logic
	 */

	void triggerUpdateInTile(TilePos pos);
	void setInTile(TilePos pos, Fluid::ID fluid);
	void setPartialInTile(TilePos pos, Fluid::ID fluid);
	void replaceInTile(TilePos pos, Fluid::ID fluid);
	void setSolid(TilePos pos, const FluidCollision &collision);
	void clearSolid(TilePos pos);
	void spawnFluidParticle(Vec2 pos, Fluid::ID fluid, Vec2 vel = {});
	int numUpdates() { return updatesB_.size(); }
	int numParticles() { return particles_.size(); }
	Fluid &getAtPos(Vec2 pos);
	bool takeFluidFromRow(TilePos pos, int y, Fluid::ID fluid);
	Fluid &takeAnyFromRow(TilePos pos, int y);
	bool isFluidCellSolid(FluidPos pos);

	void getGridInTile(TilePos pos, Fluid::ID data[sizeof(FluidInTile)]);
	void setGridInTile(TilePos pos, const Fluid::ID data[sizeof(FluidInTile)]);

	const std::unordered_set<TilePos> &getChangedTiles()
	{ return changedTiles_; }

	/*
	 * Available to friends
	 */

	void draw(Cygnet::Renderer &rnd);
	void update(float dt);
	bool tick(RTDeadline deadline);
	void tickDone()
	{ changedTiles_.clear(); }

	void serialize(proto::FluidSystem::Builder w);
	void deserialize(proto::FluidSystem::Reader r);

private:
	struct FluidParticle {
		Vec2 pos;
		Vec2 vel;
		Cygnet::Color color;
		Fluid::ID id;
		uint8_t remainingTime;
	};

	class FluidCellRef {
	public:
		FluidCellRef(Fluid::ID *value, FluidPos pos):
			value_(value),
			pos_(pos)
		{}

		void setAir(FluidSystemImpl *impl);
		bool isAir();
		bool isSolid();
		void set(FluidSystemImpl *impl, Fluid::ID id, int vx);
		int vx();
		void setVX(int vx);
		Fluid::ID id();
		void setID(FluidSystemImpl *impl, Fluid::ID id);

	private:
		Fluid::ID *value_;
		FluidPos pos_;
	};

	void triggerUpdate(FluidPos pos);
	void triggerUpdateAround(FluidPos pos);

	void applyRules(FluidPos pos);
	FluidCellRef getFluidCell(FluidPos pos);
	Fluid::ID *getFluidPtr(FluidPos pos);

	WorldPlane &plane_;

	std::unordered_set<FluidPos> updateSet_;
	std::unordered_set<FluidPos> movedSet_;
	std::unordered_set<TilePos> changedTiles_;
	std::vector<FluidPos> updatesA_;
	std::vector<FluidPos> updatesB_;
	std::vector<FluidParticle> particles_;
	TickProgress tickProgress_;
};

class FluidSystem: private FluidSystemImpl {
public:
	using FluidSystemImpl::FluidSystemImpl;

	using FluidSystemImpl::triggerUpdateInTile;
	using FluidSystemImpl::setInTile;
	using FluidSystemImpl::setPartialInTile;
	using FluidSystemImpl::replaceInTile;
	using FluidSystemImpl::setSolid;
	using FluidSystemImpl::clearSolid;
	using FluidSystemImpl::spawnFluidParticle;
	using FluidSystemImpl::numUpdates;
	using FluidSystemImpl::numParticles;
	using FluidSystemImpl::getAtPos;
	using FluidSystemImpl::takeFluidFromRow;
	using FluidSystemImpl::takeAnyFromRow;
	using FluidSystemImpl::isFluidCellSolid;
	using FluidSystemImpl::getGridInTile;
	using FluidSystemImpl::setGridInTile;
	using FluidSystemImpl::getChangedTiles;

	friend WorldPlane;
};

}
