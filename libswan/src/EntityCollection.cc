#include "EntityCollection.h"

#include "WorldPlane.h"
#include "EntityCollectionImpl.h"

namespace Swan {

Entity *EntityRef::get()
{ return coll_->getEntityFromEntry(entry_); }

const Entity *EntityRef::get() const
{ return coll_->getEntityFromEntry(entry_); }

Body *EntityRef::getBody()
{ return coll_->getEntityBodyFromEntry(entry_); }

const Body *EntityRef::getBody() const
{ return coll_->getEntityBodyFromEntry(entry_); }

void EntityRef::serialize(proto::EntityRef::Builder w)
{
	if (coll_) {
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
	} else {
		coll_ = nullptr;
		id_ = 0;
	}
}

EntityRef EntityCollection::currentEntity()
{
	return currentEntry_ ? EntityRef(this, currentEntry_) : EntityRef();
}

}
