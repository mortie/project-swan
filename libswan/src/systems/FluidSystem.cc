#include "systems/FluidSystem.h"
#include "common.h"
#include "WorldPlane.h"
#include "WorldData.h"
#include "GameIO.h"
#include "cygnet/Renderer.h"
#include "swan/constants.h"

#include <climits>
#include <stdexcept>

namespace Swan {

namespace {

// Get the 2-logarithm of a power of 2
constexpr int64_t log2OfPow2(int64_t num)
{
	constexpr int64_t lim = (CHAR_BIT * sizeof(int64_t)) - 1;
	int64_t val = -1;
	for (int64_t i = 0; i < lim; ++i) {
		if (num & ((int64_t)1 << i)) {
			if (val >= 0) {
				throw std::runtime_error("log2OfPow2 called on non-power-of-2");
			}

			val = i;
		}
	}

	if (val < 0) {
		throw std::runtime_error("log2OfPow2 called on zero");
	}

	return val;
}

void fluidPosToWorldPos(FluidPos pos, ChunkPos &cpos, Vec2i &rel)
{
	constexpr int64_t FLUID_PER_CHUNK_X = CHUNK_WIDTH * FLUID_RESOLUTION;
	constexpr int64_t PER_CHUNK_X_BITS = log2OfPow2(FLUID_PER_CHUNK_X);
	constexpr int64_t PER_CHUNK_X_MASK = (1 << PER_CHUNK_X_BITS) - 1;
	constexpr int64_t FLUID_PER_CHUNK_Y = CHUNK_HEIGHT * FLUID_RESOLUTION;
	constexpr int64_t PER_CHUNK_Y_BITS = log2OfPow2(FLUID_PER_CHUNK_Y);
	constexpr int64_t PER_CHUNK_Y_MASK = (1 << PER_CHUNK_Y_BITS) - 1;

	cpos = {
		int((pos.x & ~PER_CHUNK_X_MASK) >> PER_CHUNK_X_BITS),
		int((pos.y & ~PER_CHUNK_Y_MASK) >> PER_CHUNK_Y_BITS),
	};

	rel = {
		int(pos.x & PER_CHUNK_X_MASK),
		int(pos.y & PER_CHUNK_Y_MASK),
	};
}

Vec2 fluidPosToWorldPos(FluidPos pos)
{
	ChunkPos cpos;
	Vec2i rel;
	fluidPosToWorldPos(pos, cpos, rel);

	return {
		cpos.x * CHUNK_WIDTH + (rel.x / float(FLUID_RESOLUTION)),
		cpos.y * CHUNK_HEIGHT + (rel.y / float(FLUID_RESOLUTION)),
	};
}

TilePos fluidPosToTilePos(FluidPos pos)
{
	ChunkPos cpos;
	Vec2i rel;
	fluidPosToWorldPos(pos, cpos, rel);

	return {
		cpos.x * CHUNK_WIDTH + (rel.x / FLUID_RESOLUTION),
		cpos.y * CHUNK_HEIGHT + (rel.y / FLUID_RESOLUTION),
	};
}

FluidPos worldPosToFluidPos(Vec2 pos)
{
	pos.x += 0.5 / FLUID_RESOLUTION;
	pos.y += 0.5 / FLUID_RESOLUTION;
	return (pos * FLUID_RESOLUTION).as<int64_t>();
}

}

void FluidSystemImpl::FluidCellRef::setAir(FluidSystemImpl *impl)
{
	impl->changedTiles_.insert(fluidPosToTilePos(pos_));
	*value_ = 0;
}

bool FluidSystemImpl::FluidCellRef::isAir()
{
	return *value_ == 0;
}

bool FluidSystemImpl::FluidCellRef::isSolid()
{
	return *value_ == 1;
}

void FluidSystemImpl::FluidCellRef::set(FluidSystemImpl *impl, Fluid::ID id, int vx)
{
	impl->changedTiles_.insert(fluidPosToTilePos(pos_));
	int mode;
	if (vx < 0) {
		mode = 1;
	}
	else if (vx > 0) {
		mode = 2;
	}
	else {
		mode = 0;
	}

	*value_ = (mode << 6) | int(id);
}

int FluidSystemImpl::FluidCellRef::vx()
{
	int mode = *value_ >> 6;
	if (mode == 1) {
		return -1;
	}
	else if (mode == 2) {
		return 1;
	}
	else {
		return 0;
	}
}

void FluidSystemImpl::FluidCellRef::setVX(int vx)
{
	int mode;
	if (vx < 0) {
		mode = 1;
	}
	else if (vx > 0) {
		mode = 2;
	}
	else {
		mode = 0;
	}

	*value_ = (*value_ & 0x3f) | (mode << 6);
}

Fluid::ID FluidSystemImpl::FluidCellRef::id()
{
	return Fluid::ID(*value_ & 0x3f);
}

void FluidSystemImpl::FluidCellRef::setID(FluidSystemImpl *impl, Fluid::ID id)
{
	impl->changedTiles_.insert(fluidPosToTilePos(pos_));
	*value_ = (*value_ & 0xc0) | id;
}

void FluidSystemImpl::triggerUpdateInTile(TilePos tpos)
{
	FluidPos fpos = {
		tpos.x * FLUID_RESOLUTION - 1,
		tpos.y * FLUID_RESOLUTION - 1,
	};

	for (int64_t y = 0; y < FLUID_RESOLUTION + 2; ++y) {
		for (int64_t x = 0; x < FLUID_RESOLUTION + 2; ++x) {
			triggerUpdate(fpos.add(x, y));
		}
	}
}

void FluidSystemImpl::setInTile(TilePos pos, Fluid::ID fluid)
{
	changedTiles_.insert(pos);
	auto &chunk = plane_.getChunk(chunkPos(pos));
	auto relPos = chunkRelPos(pos);

	uint8_t *data = chunk.getFluidData();
	for (size_t y = 0; y < FLUID_RESOLUTION; ++y) {
		uint8_t *row = &data[
			(relPos.y * FLUID_RESOLUTION + y) * CHUNK_WIDTH * FLUID_RESOLUTION];
		for (size_t x = 0; x < FLUID_RESOLUTION; ++x) {
			Fluid::ID id = row[relPos.x * FLUID_RESOLUTION + x] & 0x3f;
			if (id == WorldData::AIR_FLUID_ID || id == WorldData::SOLID_FLUID_ID) {
				continue;
			}

			float vx = (x - (FLUID_RESOLUTION / 2.0 - 0.5));
			float vy = (y - (FLUID_RESOLUTION / 2.0 - 0.5));

			particles_.push_back({
				.pos = pos.as<float>().add(
					float(x) / FLUID_RESOLUTION,
					float(y) / FLUID_RESOLUTION),
				.vel = {vx, vy},
				.color = plane_.world_->getFluidByID(id).fg,
				.id = id,
				.remainingTime = 255,
			});
		}
	}

	chunk.setFluidID(relPos, fluid);
	triggerUpdateInTile(pos);
}

void FluidSystemImpl::setPartialInTile(TilePos pos, Fluid::ID fluid)
{
	changedTiles_.insert(pos);
	auto &chunk = plane_.getChunk(chunkPos(pos));
	auto relPos = chunkRelPos(pos);
	auto *data = chunk.getFluidData();

	for (size_t y = FLUID_RESOLUTION / 2; y < FLUID_RESOLUTION; ++y) {
		int gridY = relPos.y * FLUID_RESOLUTION + y;
		auto *pos = &data[gridY * FLUID_RESOLUTION * CHUNK_WIDTH];
		for (size_t x = 0; x < FLUID_RESOLUTION; ++x) {
			pos[relPos.x * FLUID_RESOLUTION + x] = fluid;
		}
	}
}

void FluidSystemImpl::replaceInTile(TilePos pos, Fluid::ID fluid)
{
	changedTiles_.insert(pos);
	auto &chunk = plane_.getChunk(chunkPos(pos));
	auto relPos = chunkRelPos(pos);

	chunk.setFluidID(relPos, fluid);
	triggerUpdateInTile(pos);
}

void FluidSystemImpl::setSolid(TilePos pos, const FluidCollision &set)
{
	changedTiles_.insert(pos);
	auto &chunk = plane_.getChunk(chunkPos(pos));
	auto relPos = chunkRelPos(pos);

	uint8_t *data = chunk.getFluidData();
	for (size_t y = 0; y < FLUID_RESOLUTION; ++y) {
		uint8_t *row = &data[
			(relPos.y * FLUID_RESOLUTION + y) * CHUNK_WIDTH * FLUID_RESOLUTION];
		for (size_t x = 0; x < FLUID_RESOLUTION; ++x) {
			if (!set[y * FLUID_RESOLUTION + x]) {
				continue;
			}

			Fluid::ID id = row[relPos.x * FLUID_RESOLUTION + x] & 0x3f;
			if (id == WorldData::AIR_FLUID_ID || id == WorldData::SOLID_FLUID_ID) {
				continue;
			}

			float vx = (x - (FLUID_RESOLUTION / 2.0 - 0.5));
			float vy = (y - (FLUID_RESOLUTION / 2.0 - 0.5));

			particles_.push_back({
				.pos = pos.as<float>().add(
					float(x) / FLUID_RESOLUTION,
					float(y) / FLUID_RESOLUTION),
				.vel = {vx, vy},
				.color = plane_.world_->getFluidByID(id).fg,
				.id = id,
				.remainingTime = 255,
			});
		}
	}

	chunk.setFluidSolid(relPos, set);
	triggerUpdateInTile(pos);
}

void FluidSystemImpl::clearSolid(TilePos pos)
{
	changedTiles_.insert(pos);
	auto &chunk = plane_.getChunk(chunkPos(pos));
	auto relPos = chunkRelPos(pos);
	chunk.clearFluidSolid(relPos);
	triggerUpdateInTile(pos);
}

void FluidSystemImpl::spawnFluidParticle(Vec2 pos, Fluid::ID fluid, Vec2 vel)
{
	particles_.push_back({
		.pos = pos,
		.vel = vel,
		.color = plane_.world_->getFluidByID(fluid).fg,
		.id = fluid,
		.remainingTime = 255,
	});
}

Fluid &FluidSystemImpl::getAtPos(Vec2 pos) {
	auto id = getFluidCell(worldPosToFluidPos(pos)).id();
	if (id == WorldData::SOLID_FLUID_ID) {
		id = WorldData::AIR_FLUID_ID;
	}
	return plane_.world_->getFluidByID(id);
}

bool FluidSystemImpl::takeFluidFromRow(TilePos pos, int y, Fluid::ID fluid) {
	FluidPos fpos = pos.as<int64_t>() * FLUID_RESOLUTION;
	fpos.y += y;

	// Serach the center tiles first, then the ones at the side.
	// Randomly decide whether to search left then right or right then left.
	int offsets[4];
	if (random() % 2) {
		offsets[0] = 1;
		offsets[1] = 2;
		offsets[2] = 0;
		offsets[3] = 3;
	} else {
		offsets[0] = 2;
		offsets[1] = 1;
		offsets[2] = 3;
		offsets[3] = 0;
	}

	for (int offset: offsets) {
		auto offsetPos = fpos.add(offset, 0);
		auto cell = getFluidCell(offsetPos);
		if (cell.id() == fluid) {
			cell.setAir(this);
			triggerUpdateAround(offsetPos);
			return true;
		}
	}

	return false;
}

Fluid &FluidSystemImpl::takeAnyFromRow(TilePos pos, int y)
{
	FluidPos fpos = pos.as<int64_t>() * FLUID_RESOLUTION;
	fpos.y += y;

	// Serach the center tiles first, then the ones at the side.
	// Randomly decide whether to search left then right or right then left.
	int offsets[4];
	if (random() % 2) {
		offsets[0] = 1;
		offsets[1] = 2;
		offsets[2] = 0;
		offsets[3] = 3;
	} else {
		offsets[0] = 2;
		offsets[1] = 1;
		offsets[2] = 3;
		offsets[3] = 0;
	}

	for (int offset: offsets) {
		auto offsetPos = fpos.add(offset, 0);
		auto cell = getFluidCell(offsetPos);
		if (cell.isAir() || cell.isSolid()) {
			continue;
		}

		auto id = cell.id();
		cell.setAir(this);
		triggerUpdateAround(offsetPos);
		return plane_.world_->getFluidByID(id);
	}

	return plane_.world_->getFluidByID(WorldData::AIR_FLUID_ID);
}

bool FluidSystemImpl::isFluidCellSolid(FluidPos gridPos)
{
	auto cell = getFluidCell(gridPos);
	return cell.isSolid();
}

void FluidSystemImpl::getGridInTile(TilePos pos, Fluid::ID *data)
{
	auto &chunk = plane_.getChunk(chunkPos(pos));
	auto rpos = chunkRelPos(pos);

	auto startX = rpos.x * FLUID_RESOLUTION;
	auto startY = rpos.y * FLUID_RESOLUTION;
	auto dataptr = data;
	for (int y = startY; y < startY + FLUID_RESOLUTION; ++y) {
		auto *row = chunk.getFluidData() + (y * CHUNK_WIDTH * FLUID_RESOLUTION);
		memcpy(dataptr, row + startX, FLUID_RESOLUTION);
		dataptr += FLUID_RESOLUTION;
	}
}

void FluidSystemImpl::setGridInTile(TilePos pos, const Fluid::ID *data)
{
	auto &chunk = plane_.getChunk(chunkPos(pos));
	chunk.setFluidModified();
	auto rpos = chunkRelPos(pos);

	FluidPos fluidPos = pos.as<int64_t>() * FLUID_RESOLUTION;

	auto startX = rpos.x * FLUID_RESOLUTION;
	auto startY = rpos.y * FLUID_RESOLUTION;
	auto dataptr = data;
	for (int y = 0; y < FLUID_RESOLUTION; ++y) {
		auto *row = chunk.getFluidData() + ((startY + y) * CHUNK_WIDTH * FLUID_RESOLUTION);
		memcpy(row + startX, dataptr, FLUID_RESOLUTION);
		dataptr += FLUID_RESOLUTION;

		for (int x = -1; x < FLUID_RESOLUTION + 1; ++x) {
			triggerUpdate(fluidPos.add(x, y));
		}
	}

	for (int x = -1; x < FLUID_RESOLUTION + 1; ++x) {
		triggerUpdate(fluidPos.add(x, -1));
		triggerUpdate(fluidPos.add(x, FLUID_RESOLUTION + 1));
	}
}

void FluidSystemImpl::draw(Cygnet::Renderer &rnd)
{
	for (auto &particle: particles_) {
		if (rnd.isCulled(particle.pos)) {
			continue;
		}

		rnd.drawParticle({
			.pos = particle.pos,
			.size = {1.0 / FLUID_RESOLUTION, 1.0 / FLUID_RESOLUTION},
			.color = particle.color,
		});
	}

	if (plane_.game_->debug_.fluidParticleLocations) {
		for (auto &particle: particles_) {
			rnd.drawRect(Cygnet::Renderer::DrawRect{
				.pos = fluidPosToWorldPos(worldPosToFluidPos(particle.pos))
					.add(-0.05, -0.05)
					.add(0.5 / FLUID_RESOLUTION, 0.5 / FLUID_RESOLUTION),
				.size = {0.1, 0.1},
				.fill = {},
			});
		}
	}
}

void FluidSystemImpl::update(float dt)
{
	auto spawnMist = [&](const FluidParticle &particle) {
		if (plane_.game_->renderer_.isCulled(particle.pos)) {
			return;
		}

		for (int i = 0; i < int(randfloat() * 6); ++i) {
			plane_.game_->spawnParticle({
				.pos = {
					particle.pos.x + (randfloat() - 0.5f) * 0.2f,
					particle.pos.y,
				},
				.vel = {
					(randfloat() - 0.5f) * 4.0f,
					randfloat() * -2.0f - 2.0f,
				},
				.size = {1.0 / 8, 1.0 / 8},
				.color = particle.color,
				.lifetime = randfloat() * 0.3f + 0.1f,
			});
		}
	};

	for (size_t i = 0; i < particles_.size();) {
		auto &particle = particles_[i];

		int vx = particle.vel.x < -0.1 ? -1 : particle.vel.x > 0.1 ? 1 : 0;
		int vy = particle.vel.y < -0.1 ? -1 : 1;

		FluidPos pos = worldPosToFluidPos(particle.pos);
		FluidCellRef nearbyX = getFluidCell(pos.add(vx, 0));
		FluidCellRef nearbyY = getFluidCell(pos.add(0, vy));

		if (nearbyX.isAir() && nearbyY.isAir()) {
			particle.vel += (particle.vel * -0.9) * dt;
			particle.vel.y += 20 * dt;
			particle.pos += particle.vel * dt;
			i += 1;
			continue;
		}

		FluidCellRef self = getFluidCell(pos);
		if (self.isAir()) {
			self.set(this, particle.id, vx);
			spawnMist(particle);
			triggerUpdateAround(pos);
			particles_[i] = particles_.back();
			particles_.pop_back();
			continue;
		}

		if (nearbyX.isAir()) {
			nearbyX.set(this, particle.id, vx);
			spawnMist(particle);
			triggerUpdateAround(pos.add(vx, 0));
			particles_[i] = particles_.back();
			particles_.pop_back();
			continue;
		}

		if (nearbyY.isAir()) {
			nearbyY.set(this, particle.id, vx);
			spawnMist(particle);
			triggerUpdateAround(pos.add(0, vy));
			particles_[i] = particles_.back();
			particles_.pop_back();
			continue;
		}

		auto invNearbyY = getFluidCell(pos.add(0, -vy));
		if (invNearbyY.isAir()) {
			invNearbyY.set(this, particle.id, vx);
			spawnMist(particle);
			triggerUpdateAround(pos.add(0, -vy));
			particles_[i] = particles_.back();
			particles_.pop_back();
			continue;
		}

		if (!nearbyY.isSolid() && particle.vel.y > 0.1) {
			particle.vel.y = 0.1;
		}

		if (vx != 0 && nearbyX.isSolid()) {
			particle.vel.x *= -1;
		}

		FluidCellRef oppositeNearbyY = getFluidCell(pos.add(0, -vy));
		if (nearbyY.isSolid() && !oppositeNearbyY.isSolid()) {
			particle.vel.y *= -1;
		} else {
			particle.vel.y -= 5 * dt;
		}

		particle.pos += particle.vel * dt;
		i += 1;
	}
}

bool FluidSystemImpl::tick(RTDeadline deadline)
{
	if (tickProgress_.updateIndex == 0) {
		updateSet_.clear();
		movedSet_.clear();
		updatesB_.clear();
		std::swap(updatesA_, updatesB_);

		// Tick particles, and delete old ones
		for (size_t i = 0; i < particles_.size();) {
			if (particles_[i].remainingTime == 0) {
				particles_[i] = particles_.back();
				particles_.pop_back();
				continue;
			}

			if (random() % 2) {
				particles_[i].remainingTime -= 1;
			}
			i += 1;
		}

		// Randomize update order
		for (size_t i = 1; i < updatesB_.size(); ++i) {
			size_t newIndex = random() % (updatesB_.size() - i) + i;
			if (i != newIndex) {
				std::swap(updatesB_[i], updatesB_[newIndex]);
			}
		}

	}

	// Run the updates
	RTClock clock;
	size_t index = tickProgress_.updateIndex;
	size_t lim = updatesB_.size();
	while (index < lim) {
		for (size_t j = 0; j < 100 && index < lim; ++j) {
			applyRules(updatesB_[index++]);
		}

		if (deadline.passed()) {
			tickProgress_.updateIndex = index;
			return false;
		}
	}

	tickProgress_.updateIndex = 0;
	return true;
}

void FluidSystemImpl::serialize(proto::FluidSystem::Builder w)
{
	auto updatesW = w.initUpdates(updatesA_.size());
	for (size_t i = 0; i < updatesA_.size(); ++i) {
		updatesW[i].setX(updatesA_[i].x);
		updatesW[i].setY(updatesA_[i].y);
	}

	auto particlesW = w.initParticles(particles_.size());
	for (size_t i = 0; i < particles_.size(); ++i) {
		particlesW[i].setId(particles_[i].id);
		auto posW = particlesW[i].initPos();
		posW.setX(particles_[i].pos.x);
		posW.setY(particles_[i].pos.y);
		auto velW = particlesW[i].initVel();
		velW.setX(particles_[i].vel.x);
		velW.setY(particles_[i].vel.y);
	}
}

void FluidSystemImpl::deserialize(proto::FluidSystem::Reader r)
{
	updatesA_.clear();
	updatesA_.reserve(r.getUpdates().size());
	for (auto update: r.getUpdates()) {
		updatesA_.push_back({update.getX(), update.getY()});
	}

	particles_.clear();
	particles_.reserve(r.getParticles().size());
	for (auto particle: r.getParticles()) {
		auto pos = particle.getPos();
		auto vel = particle.getVel();
		particles_.push_back({
			.pos = {pos.getX(), pos.getY()},
			.vel = {vel.getX(), vel.getY()},
			.color = plane_.world_->getFluidByID(particle.getId()).fg,
			.id = particle.getId(),
			.remainingTime = particle.getRemainingTime(),
		});
	}
}

void FluidSystemImpl::triggerUpdate(FluidPos pos)
{
	if (updateSet_.contains(pos)) {
		return;
	}

	updateSet_.insert(pos);
	updatesA_.push_back(pos);
}

void FluidSystemImpl::triggerUpdateAround(FluidPos pos)
{
	triggerUpdate(pos);
	triggerUpdate(pos.add(-1, -1));
	triggerUpdate(pos.add(0, -1));
	triggerUpdate(pos.add(1, -1));
	triggerUpdate(pos.add(-1, 0));
	triggerUpdate(pos.add(0, 0));
	triggerUpdate(pos.add(1, 0));
	triggerUpdate(pos.add(-1, 1));
	triggerUpdate(pos.add(0, 1));
	triggerUpdate(pos.add(1, 1));
}

void FluidSystemImpl::applyRules(FluidPos pos)
{
	if (movedSet_.contains(pos)) {
		return;
	}
	movedSet_.insert(pos);

	FluidCellRef self = getFluidCell(pos);
	Fluid::ID id = self.id();
	if (id <= WorldData::SOLID_FLUID_ID || id >= WorldData::INVALID_FLUID_ID) {
		return;
	}

	int vx = self.vx();

	auto belowPos = pos.add(0, 1);
	FluidCellRef below = getFluidCell(belowPos);
	if (below.isAir()) {
		triggerUpdateAround(pos);

		if (vx != 0) {
			FluidCellRef nearbyBelow = getFluidCell(belowPos.add(vx, 0));
			FluidCellRef nearby = getFluidCell(pos.add(vx, 0));
			if (nearbyBelow.isAir() && nearby.isAir()) {
				self.setAir(this);
				particles_.push_back({
					.pos = fluidPosToWorldPos(pos),
					.vel = {float(vx) * 5, 0},
					.color = plane_.world_->getFluidByID(id).fg,
					.id = id,
					.remainingTime = 255,
				});
				return;
			}
		}

		auto below2Pos = belowPos.add(0, 1);
		FluidCellRef below2 = getFluidCell(below2Pos);
		if (below2.isAir()) {
			self.setAir(this);
			particles_.push_back({
				.pos = fluidPosToWorldPos(pos),
				.vel = {0, 5},
				.color = plane_.world_->getFluidByID(id).fg,
				.id = id,
				.remainingTime = 255,
			});
			return;
		}

		triggerUpdateAround(belowPos);
		self.setAir(this);
		below.set(this, id, self.vx());
		movedSet_.insert(belowPos);
		return;
	}

	if (below.id() != id) {
		auto &fluid = plane_.world_->getFluidByID(id);
		auto &belowFluid = plane_.world_->getFluidByID(below.id());
		if (fluid.density > belowFluid.density) {
			self.setID(this, below.id());
			below.setID(this, id);
			triggerUpdateAround(pos);
			triggerUpdateAround(belowPos);
			movedSet_.insert(belowPos);
			return;
		}
	}

	if (vx == 0) {
		// 1 or -1
		int ax = 1 - (random() % 2) * 2;
		int bx = -ax;

		auto aPos = pos.add(ax, 0);
		auto a = getFluidCell(aPos);
		auto aID = a.id();
		if (aID != WorldData::SOLID_FLUID_ID && aID != id) {
			self.setID(this, aID);
			a.set(this, id, ax);
			triggerUpdateAround(pos);
			triggerUpdateAround(aPos);
			return;
		}

		auto bPos = pos.add(bx, 0);
		auto b = getFluidCell(bPos);
		auto bID = b.id();
		if (bID != WorldData::SOLID_FLUID_ID && bID != id) {
			self.setID(this, bID);
			b.set(this, id, bx);
			triggerUpdateAround(pos);
			triggerUpdateAround(bPos);
			return;
		}

		return;
	}

	auto nearbyPos = pos.add(vx, 0);
	auto nearby = getFluidCell(nearbyPos);
	if (nearby.isAir()) {
		triggerUpdateAround(pos);
		triggerUpdateAround(nearbyPos);
		nearby.set(this, id, vx);
		self.setAir(this);
		movedSet_.insert(nearbyPos);
		return;
	}

	triggerUpdateAround(pos);
	self.setVX(0);
}

FluidSystemImpl::FluidCellRef FluidSystemImpl::getFluidCell(FluidPos pos)
{
	return FluidCellRef(getFluidPtr(pos), pos);
}

Fluid::ID *FluidSystemImpl::getFluidPtr(FluidPos pos)
{
	ChunkPos cpos;
	Vec2i rel;
	fluidPosToWorldPos(pos, cpos, rel);

	auto &chunk = plane_.getChunk(cpos);
	chunk.setFluidModified();
	return &chunk.getFluidData()[(rel.y * CHUNK_WIDTH * FLUID_RESOLUTION) + rel.x];
}

}
