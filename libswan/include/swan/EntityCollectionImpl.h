#pragma once

#include "EntityCollection.h"
#include "WorldPlane.h"
#include "GameIO.h"
#include "kjutil.h"
#include "SlotAllocator.h"
#include <cstdint>
#include <fstream>

#include <capnp/message.h>
#include <capnp/serialize-packed.h>
#include <memory>
#include <new>
#include <type_traits>
#include <unordered_map>

namespace Swan {

template<typename Ent>
class EntityCollectionImpl final: public EntityCollection {
public:
	EntityCollectionImpl(std::string name): name_(std::move(name))
	{}

	template<typename ... Args>
	EntityRef spawn(Ctx &ctx, Args && ... args);
	EntityRef spawnMove(Ctx &ctx, Ent &&ent);

	EntityRef spawn(Ctx &ctx) override;
	EntityRef spawn(Ctx &ctx, kj::BufferedInputStream &data) override;

	size_t size() override { return alloc_.size(); }
	const std::string &name() const override { return name_; }
	std::type_index type() const override { return typeid(Ent); }

	bool hasUpdated() override
	{
		return (
			size() > 0 ||
			newEntitiesThisTick_.size() > 0 ||
			despawnedEntitiesThisTick_.size() > 0);
	}

	void update(Ctx &ctx, float dt) override;
	void tick(Ctx &ctx, float dt) override;
	void tick2(Ctx &ctx, float dt) override;
	void tickDone(Ctx &ctx) override;
	void draw(Ctx &ctx, Cygnet::Renderer &rnd) override;
	void erase(Ctx &ctx, EntityRef ref) override;
	void onWorldLoaded(Ctx &ctx) override;

	Entity *getEntityFromEntry(GenericEntityEntry *entry) override;
	Body *getEntityBodyFromEntry(GenericEntityEntry *entry) override;
	GenericEntityEntry *getEntryFromID(uint64_t id) override;

	void serialize(
		Ctx &ctx, proto::EntitySystem::Collection::Builder w) override;
	void deserialize(
		Ctx &ctx, proto::EntitySystem::Collection::Reader r) override;

	void serializeUpdates(
		Ctx &ctx, mp_proto::EntityCollectionUpdate::Builder w) override;
	void deserializeUpdates(
		Ctx &ctx, mp_proto::EntityCollectionUpdate::Reader w) override;

private:
	struct AllocEntry:
		GenericEntityEntry,
		SlotAllocatorDetail::DefaultEntry<Ent>
	{};

	struct AllocSpec: SlotAllocatorDetail::DefaultSpec<Ent> {
		using Entry = AllocEntry;
	};

	using Alloc = SlotAllocator<Ent, AllocSpec>;

	struct Slot {
		SlotAllocatorDetail::Index index = 0;
		Alloc::EntryT *entry = nullptr;
	};

	template<typename ...Args>
	AllocEntry *allocEntity(uint64_t id, Args &&...args);
	void eraseSlot(Ctx &ctx, Slot slot);

	template<typename Func>
	void iterate(Func func);

	const std::string name_;
	Alloc alloc_;
	uint64_t nextId_ = 1;
	bool hasTicked_ = false;
	std::unordered_map<uint64_t, Slot> idToSlot_;
	std::vector<uint64_t> newEntitiesThisTick_;
	std::vector<uint64_t> despawnedEntitiesThisTick_;
};

/*
 * EntityCollection
 */

template<typename Ent, typename ... Args>
EntityRef EntityCollection::spawn(Ctx &ctx, Args &&...args)
{
	auto *impl = (EntityCollectionImpl<Ent> *)this;
	return impl->spawn(ctx, std::forward<Args>(args)...);
}

template<typename Ent>
EntityRef EntityCollection::spawnMove(Ctx &ctx, Ent &&ent)
{
	auto *impl = (EntityCollectionImpl<Ent> *)this;
	return impl->spawnMove(ctx, std::move(ent));
}

/*
 * EntityCollectionImpl
 */

template<typename Ent>
template<typename ...Args>
EntityCollectionImpl<Ent>::AllocEntry *
EntityCollectionImpl<Ent>::allocEntity(uint64_t id, Args &&...args)
{
	auto [index, entry] = alloc_.allocCustomInit([&](auto index, auto entry) {
		GenericEntityEntry *prevEntry = currentEntry_;
		currentEntry_ = entry;
		entry->id = id;
		entry->create(std::forward<Args>(args)...);
		currentEntry_ = prevEntry;
	});
	Slot &slot = idToSlot_[id];
	slot.index = index;
	slot.entry = entry;
	newEntitiesThisTick_.push_back(id);
	return entry;
}

template<typename Ent>
void EntityCollectionImpl<Ent>::eraseSlot(Ctx &ctx, Slot slot)
{
	ZoneScopedN(__PRETTY_FUNCTION__);

	if (slot.entry->id == 0) {
		Swan::warn
			<< "Attempt to delete non-existent '" << name_
			<< "' entity slot\n";
		return;
	}

	despawnedEntitiesThisTick_.push_back(slot.entry->id);

	if constexpr (std::is_base_of_v<BodyTrait, Ent> ) {
		Body &body = slot.entry->get().get(BodyTrait::Tag{});
		ctx.plane.getChunk(body.chunkPos).entities_.erase(EntityRef(this, slot.entry));
	}

	slot.entry->id = 0;
	alloc_.erase(slot.index);
	idToSlot_.erase(slot.entry->id);
}

template<typename Ent>
template<typename Func>
void EntityCollectionImpl<Ent>::iterate(Func func)
{
	for (auto &entry: alloc_) {
		currentEntry_ = &entry;
		func(entry);
	}
	currentEntry_ = nullptr;
}

template<typename Ent>
template<typename ...Args>
EntityRef EntityCollectionImpl<Ent>::spawn(Ctx &ctx, Args &&...args)
{
	uint64_t id = nextId_++;

	auto *entry = allocEntity(id, ctx, std::forward<Args>(args)...);
	newEntitiesThisTick_.push_back(id);

	if constexpr (std::is_base_of_v<BodyTrait, Ent> ) {
		Body &body = entry->get().get(BodyTrait::Tag{});
		body.pos -= body.size / 2;
		body.chunkPos = chunkPos({tilePos(body.pos)});
		auto &chunk = ctx.plane.getChunk(body.chunkPos);
		chunk.entities_.insert(EntityRef(this, entry));
	}

	return EntityRef(this, entry);
}

template<typename Ent>
EntityRef EntityCollectionImpl<Ent>::spawnMove(Ctx &ctx, Ent &&ent)
{
	uint64_t id = nextId_++;

	AllocEntry *entry = allocEntity(id, std::move(ent));
	newEntitiesThisTick_.push_back(id);

	if constexpr (std::is_base_of_v<BodyTrait, Ent> ) {
		Body &body = entry->get().get(BodyTrait::Tag{});
		body.pos -= body.size / 2;
		body.chunkPos = chunkPos({tilePos(body.pos)});
		auto &chunk = ctx.plane.getChunk(body.chunkPos);
		chunk.entities_.insert({this, id});
	}

	return EntityRef(this, entry);
}

template<typename Ent>
EntityRef EntityCollectionImpl<Ent>::spawn(Ctx &ctx)
{
	AllocEntry *entry = allocEntity(nextId_++, ctx);
	return EntityRef(this, entry);
}

template<typename Ent>
EntityRef EntityCollectionImpl<Ent>::spawn(
	Ctx &ctx, kj::BufferedInputStream &data)
{
	AllocEntry *entry = allocEntity(nextId_++, ctx);

	newEntitiesThisTick_.push_back(entry->id);

	auto *prevCurrentEntry = currentEntry_;
	currentEntry_ = entry;

	capnp::PackedMessageReader reader(data);
	try {
		entry->get().deserialize(ctx, reader);
	} catch (std::exception &ex) {
		warn << "Failed to spawn " << name_ << ": " << ex.what();
		erase(ctx, EntityRef(this, entry));
		return {};
	}

	currentEntry_ = prevCurrentEntry;
	return EntityRef(this, entry);
}

template<typename Ent>
void EntityCollectionImpl<Ent>::update(Ctx &ctx, float dt)
{
	ZoneScopedN(__PRETTY_FUNCTION__);
	iterate([&](AllocEntry &entry) {
		entry.get().update(ctx, dt);
	});
}

template<typename Ent>
void EntityCollectionImpl<Ent>::tick(Ctx &ctx, float dt)
{
	ZoneScopedN(__PRETTY_FUNCTION__);

	iterate([&](AllocEntry &entry) {
		ZoneScopedN("tick");
		entry.get().tick(ctx, dt);

		if constexpr (std::is_base_of_v<BodyTrait, Ent> ) {
			Body &body = entry.get().get(BodyTrait::Tag{});
			auto newChunkPos = chunkPos(tilePos(body.pos));
			if (hasTicked_ && newChunkPos == body.chunkPos) {
				return;
			}

			EntityRef ref(this, &entry);
			ctx.plane.getChunk(body.chunkPos).entities_.erase(ref);
			ctx.plane.getChunk(newChunkPos).entities_.insert(ref);
			body.chunkPos = newChunkPos;
		}
	});

	hasTicked_ = true;
}

template<typename Ent>
void EntityCollectionImpl<Ent>::tick2(Ctx &ctx, float dt)
{
	ZoneScopedN(__PRETTY_FUNCTION__);
	iterate([&](AllocEntry &entry) {
		ZoneScopedN("tick2");
		entry.get().tick2(ctx, dt);
	});
}

template<typename Ent>
void EntityCollectionImpl<Ent>::tickDone(Ctx &ctx)
{
	newEntitiesThisTick_.clear();
	despawnedEntitiesThisTick_.clear();
}

template<typename Ent>
void EntityCollectionImpl<Ent>::draw(Ctx &ctx, Cygnet::Renderer &rnd)
{
	ZoneScopedN(__PRETTY_FUNCTION__);
	iterate([&](AllocEntry &entry) {
		ZoneScopedN("draw");
		entry.get().draw(ctx, rnd);
	});

	if constexpr (std::is_base_of_v<BodyTrait, Ent> ) {
		if (ctx.game.debug_.drawCollisionBoxes) {
			iterate([&](AllocEntry &entry) {
				auto &body = entry.get().get(BodyTrait::Tag{});
				rnd.drawRect({body.pos, body.size});
			});
		}
	}

	if (!rnd.assertUIViewStackEmpty()) {
		warn << "UI view stack is not empty after drawing " << name() << '!';
	}
}

template<typename Ent>
void EntityCollectionImpl<Ent>::erase(Ctx &ctx, EntityRef ref)
{
    if (!ref) {
        return;
    }

    assert(ref.collection() == this);
    eraseSlot(ctx, idToSlot_.at(ref.id()));
}

template<typename Ent>
void EntityCollectionImpl<Ent>::onWorldLoaded(Ctx &ctx)
{
	iterate([&](AllocEntry &entry) {
		entry.get().onWorldLoaded(ctx);
	});
}

template<typename Ent>
Entity *EntityCollectionImpl<Ent>::getEntityFromEntry(GenericEntityEntry *entry)
{
	return &(static_cast<AllocEntry *>(entry)->get());
}

template<typename Ent>
Body *EntityCollectionImpl<Ent>::getEntityBodyFromEntry(GenericEntityEntry *entry)
{
	if constexpr (std::is_base_of_v<BodyTrait, Ent> ) {
		AllocEntry *ent = static_cast<AllocEntry *>(entry);
		return &ent->get().get(BodyTrait::Tag{});
	}

	return nullptr;
}

template<typename Ent>
GenericEntityEntry *EntityCollectionImpl<Ent>::getEntryFromID(uint64_t id)
{
	return idToSlot_.at(id).entry;
}

template<typename Ent>
void EntityCollectionImpl<Ent>::serialize(
	Ctx &ctx, proto::EntitySystem::Collection::Builder w)
{
	std::string sanitizedName;
	if (ctx.game.debug_.outputEntityProto) {
		sanitizedName = name_;
		for (auto &ch: sanitizedName) {
			if (ch == ':') {
				ch = '_';
			}
		}
	}

	// TODO: Do this more intelligently somehow
	auto scratch = kjZeroedArray<capnp::word>(1024);
	kj::VectorOutputStream stream;

	w.setName(name_);
	w.setNextID(nextId_);
	auto entities = w.initEntities(alloc_.size());
	size_t i = 0;
	iterate([&](AllocEntry &entry) {
		auto &ent = entry.get();
		entities[i].setId(entry.id);

		capnp::MallocMessageBuilder mb;
		ent.serialize(ctx, mb);

		stream.clear();
		capnp::writePackedMessage(stream, mb);

		auto arr = stream.getArray();
		auto data = entities[i].initData(arr.size());
		memcpy(&data.front(), &arr.front(), arr.size());

		if (ctx.game.debug_.outputEntityProto) {
			auto path = cat("ent.", sanitizedName, ".", entry.id, ".bin");
			std::ofstream f(path);
			if (f) {
				info << "Writing entity to " << path << "...";
				f.write((char *)&arr.front(), arr.size());
			} else {
				warn << "Failed to open " << path << '!';
			}
		}

		i += 1;
	});
}

template<typename Ent>
void EntityCollectionImpl<Ent>::deserialize(
	Ctx &ctx, proto::EntitySystem::Collection::Reader r)
{
	iterate([&](AllocEntry &entry) {
		entry.id = 0;
	});
	alloc_.clear();

	nextId_ = r.getNextID();
	hasTicked_ = false;

	for (auto entity: r.getEntities()) {
		auto entry = allocEntity(entity.getId(), ctx);

		auto data = entity.getData();
		kj::ArrayInputStream stream(data);
		capnp::PackedMessageReader reader(stream);
		try {
			currentEntry_ = entry;
			entry->get().deserialize(ctx, reader);
		} catch (std::exception &ex) {
			warn << "Failed to deserialize " << name_ << " entity: " << ex.what();
			erase(ctx, EntityRef(this, entry));
		}
	}

	currentEntry_ = nullptr;
}

template<typename Ent>
void EntityCollectionImpl<Ent>::serializeUpdates(
	Ctx &ctx, mp_proto::EntityCollectionUpdate::Builder w)
{
	// TODO: Do this more intelligently somehow
	auto scratch = kjZeroedArray<capnp::word>(1024);
	kj::VectorOutputStream stream;

	auto newEntities = w.initNewEntities(newEntitiesThisTick_.size());
	for (size_t i = 0; auto id: newEntitiesThisTick_) {
		newEntities.set(i++, id);
	}

	auto despawnedEntities = w.initDespawnedEntities(despawnedEntitiesThisTick_.size());
	for (size_t i = 0; auto id: despawnedEntitiesThisTick_) {
		despawnedEntities.set(i++, id);
	}

	std::vector<AllocEntry *> updatedSlots;
	iterate([&](AllocEntry &entry) {
		if (entry.get().hasUpdated()) {
			updatedSlots.push_back(&entry);
		}
	});

	auto entities = w.initUpdatedEntities(updatedSlots.size());
	size_t index = 0;
	for (auto entry: updatedSlots) {
		auto entity = entities[index++];
		entity.setId(entry->id);

		capnp::MallocMessageBuilder mb;
		entry->get().serializeUpdates(ctx, mb);

		stream.clear();
		capnp::writePackedMessage(stream, mb);

		auto arr = stream.getArray();
		auto data = entity.initData(arr.size());
		memcpy(&data.front(), &arr.front(), arr.size());
	}
}

template<typename Ent>
void EntityCollectionImpl<Ent>::deserializeUpdates(
	Ctx &ctx, mp_proto::EntityCollectionUpdate::Reader r)
{
	// Despawn despawned entities
	for (uint64_t id: r.getDespawnedEntities()) {
		eraseSlot(ctx, idToSlot_[id]);
	}

	// Spawn new entities
	for (uint64_t id: r.getNewEntities()) {
		if (idToSlot_.contains(id)) {
			warn << "Was told that ID " << id << " just spawned, but it already exists!";
			continue;
		}

		allocEntity(id, ctx);
	}

	// Deserialize updated entities
	for (auto entity: r.getUpdatedEntities()) {
		uint64_t id = entity.getId();

		auto it = idToSlot_.find(id);
		if (it == idToSlot_.end()) {
			warn << "Update for non-existent entity with ID " << id;
			continue;
		}

		Slot &slot = it->second;

		// This is gonna need some updates for netcode optimization too
		auto data = entity.getData();
		kj::ArrayInputStream stream(data);
		capnp::PackedMessageReader reader(stream);
		currentEntry_ = slot.entry;
		try {
			slot.entry->get().deserializeUpdates(ctx, reader);
		} catch (std::exception &ex) {
			warn << "Failed to deserialize " << name_ << " entity: " << ex.what();
		}
	}

	currentEntry_ = nullptr;
}

}
