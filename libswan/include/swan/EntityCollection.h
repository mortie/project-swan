#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <typeindex>
#include <functional>
#include <stdint.h>

#include "SlotAllocator.h"
#include "common.h"
#include "Entity.h"
#include "traits/BodyTrait.h"
#include "swan.capnp.h"
#include "multiplayer.capnp.h"

namespace Swan {

class EntityCollection;
class EntitySystemImpl;

struct GenericEntityEntry {
	uint64_t id;
};

class EntityRef {
public:
	EntityRef() {}
	EntityRef(EntityCollection *coll, GenericEntityEntry *entry):
		id_(entry->id),
		coll_(coll),
		entry_(entry)
	{
		assert(coll);
		assert(entry);
		assert(id_ > 0);
	}

	bool exists() const { return entry_ && id_ == entry_->id; };
	operator bool() const { return exists(); }

	Entity *get();
	const Entity *get() const;

	Entity &operator*() { return *get(); }
	const Entity &operator*() const { return *get(); }
	Entity *operator->() { return get(); }
	const Entity *operator->() const { return get(); }

	friend bool operator==(const EntityRef &a, const EntityRef &b)
	{ return a.coll_ == b.coll_ && a.id_ == b.id_; }

	Body *getBody();
	const Body *getBody() const;

	template<typename T>
	T *as() { return dynamic_cast<T *>(get()); }

	template<typename Trait>
	auto *trait();

	uint64_t id() const { return id_; }
	EntityCollection *collection() { return coll_; }
	const EntityCollection *collection() const { return coll_; }

	void serialize(proto::EntityRef::Builder w);
	void deserialize(Ctx &ctx, proto::EntityRef::Reader r);

private:
	// Invariant: All these values are either valid pointers,
	// or their initial values
	uint64_t id_ = 0;
	EntityCollection *coll_ = nullptr;
	GenericEntityEntry *entry_ = nullptr;

	friend std::hash<EntityRef>;
	friend std::ostream &operator<<(std::ostream &, const EntityRef &);
};

class EntityCollection {
public:
	struct Factory {
		std::string name;
		std::unique_ptr<EntityCollection> (*const create)(std::string name);
	};

	virtual ~EntityCollection() = default;

	template<typename Ent, typename ...Args>
	EntityRef spawn(Ctx &ctx, Args &&...args);
	template<typename Ent>
	EntityRef spawnMove(Ctx &ctx, Ent &&ent);

	EntityRef currentEntity();

	virtual const std::string &name() const = 0;
	virtual std::type_index type() const = 0;

	// TODO: This should track updates cleverly
	virtual bool hasUpdated() = 0;

	virtual size_t size() = 0;

	virtual EntityRef spawn(Ctx &ctx) = 0;
	virtual EntityRef spawn(Ctx &ctx, kj::BufferedInputStream &data) = 0;
	virtual void update(Ctx &ctx, float dt) = 0;
	virtual void tick(Ctx &ctx, float dt) = 0;
	virtual void tick2(Ctx &ctx, float dt) = 0;
	virtual void tickDone(Ctx &ctx) = 0;
	virtual void draw(Ctx &ctx, Cygnet::Renderer &rnd) = 0;
	virtual void erase(Ctx &ctx, EntityRef ref) = 0;
	virtual void onWorldLoaded(Ctx &ctx) = 0;

	virtual Entity *getEntityFromEntry(GenericEntityEntry *entry) = 0;
	virtual Body *getEntityBodyFromEntry(GenericEntityEntry *entry) = 0;
	virtual GenericEntityEntry *getEntryFromID(uint64_t id) = 0;

	virtual void serialize(
		Ctx &ctx, proto::EntitySystem::Collection::Builder w) = 0;
	virtual void deserialize(
		Ctx &ctx, proto::EntitySystem::Collection::Reader r) = 0;

	virtual void serializeUpdates(
		Ctx &ctx, mp_proto::EntityCollectionUpdate::Builder w) = 0;
	virtual void deserializeUpdates(
		Ctx &ctx, mp_proto::EntityCollectionUpdate::Reader r) = 0;

protected:
	GenericEntityEntry *currentEntry_ = nullptr;
};

template<typename Trait>
auto *EntityRef::trait()
{
	using Tag = typename Trait::Tag;
	auto *t = dynamic_cast<Trait *>(get());
	if (!t) {
		return (decltype(&t->get(Tag{}))) nullptr;
	}

	return &t->get(Tag{});
};

inline std::ostream &operator<<(std::ostream &os, const EntityRef &ref)
{
	if (ref.exists()) {
		os << "(EntityRef" << ref.collection()->name() << " #" << ref.id() << ')';
	} else if (ref.entry_) {
		os << "(stale EntityRef" << ref.collection()->name() << " #" << ref.id() << ')';
	} else {
		os << "(EntityRef nil)";
	}
	return os;
}

}

namespace std {

template<>
struct hash<Swan::EntityRef> {
	size_t operator()(const Swan::EntityRef &ref) const
	{
		return
			std::hash<uint64_t>{}(ref.id()) ^
			std::hash<void *>{}(ref.coll_);
	}
};

}
