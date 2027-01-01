#include "EntityCollection.h"

#include "WorldPlane.h"

namespace Swan {

Entity *EntityRef::get()
{
	if (!exists()) {
		return nullptr;
	}

	return coll_->getEntityFromEntry(entry_);
}

const Entity *EntityRef::get() const
{
	if (!exists()) {
		return nullptr;
	}

	return coll_->getEntityFromEntry(entry_);
}

Body *EntityRef::getBody()
{
	if (!exists()) {
		return nullptr;
	}

	return coll_->getEntityBodyFromEntry(entry_);
}

const Body *EntityRef::getBody() const
{
	if (!exists()) {
		return nullptr;
	}

	return coll_->getEntityBodyFromEntry(entry_);
}

void EntityRef::serialize(proto::EntityRef::Builder w)
{
	if (exists()) {
		w.setCollection(coll_->name());
		w.setId(id_);
	} else {
		w.setCollection(nullptr);
	}
}

void EntityRef::deserialize(Ctx &ctx, proto::EntityRef::Reader r)
{
	if (r.hasCollection()) {
		coll_ = ctx.plane.entities().getCollectionOf(r.getCollection().cStr());
		id_ = r.getId();
		entry_ = coll_->getEntryFromID(id_);
	} else {
		coll_ = nullptr;
		id_ = 0;
		entry_ = nullptr;
	}
}

EntityRef EntityCollection::currentEntity()
{
	return currentEntry_ ? EntityRef(this, currentEntry_) : EntityRef();
}

}
