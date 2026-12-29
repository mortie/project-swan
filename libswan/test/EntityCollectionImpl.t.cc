#include "EntityCollectionImpl.h"

#include "lib/test.h"
#include <cstdint>

using namespace Swan;

class TestEntity final: public Entity {
public:
	using Proto = proto::Vec2;

	TestEntity(Ctx &) {}
	TestEntity(Ctx &, Vec2 vec): vec_(vec) {}

	void deserialize(Ctx &, capnp::MessageReader &mb) override
	{
		auto root = mb.getRoot<Proto>();
		vec_.x = root.getX();
		vec_.y = root.getY();
	}

	void serialize(Ctx &, capnp::MessageBuilder &mb) override
	{
		auto root = mb.initRoot<Proto>();
		root.setX(vec_.x);
		root.setY(vec_.y);
	}

	Vec2 vec_;
};

using Coll = EntityCollectionImpl<TestEntity>;

namespace {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
#pragma GCC diagnostic ignored "-Wnull-dereference"
__attribute__((noinline, optnone, optimize("O0")))
Ctx &nullContext()
{
	// This is naughty and technically UB.
	// However nothing we do *actually* requires accessing anything on the context,
	// and constructing a proper Swan context involves a whole lot of machinery.
	// So using a "null reference" is *fine*.
	return *(Ctx *)nullptr;
	#pragma GCC diagnostic pop
}
#pragma GCC diagnostic pop
}

TEST("Basic insert/erase")
{
	Coll coll("test");
	auto ref = coll.spawn(nullContext());
	expect(ref);
	coll.erase(nullContext(), ref);
	expect(!ref);
}

TEST("Erase entities in order")
{
	Coll coll("test");
	std::vector<EntityRef> vec;
	vec.reserve(10);
	for (int i = 0; i < 10; ++i) {
		vec.push_back(coll.spawn(nullContext()));
	}

	for (int i = 0; i < 10; ++i) {
		expect(vec[i]);
		coll.erase(nullContext(), vec[i]);
		expect(!vec[i]);
	}
}

TEST("Erase entities reversed")
{
	Coll coll("test");
	std::vector<EntityRef> vec;
	vec.reserve(10);
	for (int i = 0; i < 10; ++i) {
		vec.push_back(coll.spawn(nullContext()));
	}

	for (int i = 0; i < 10; ++i) {
		expect(vec[9 - i]);
		coll.erase(nullContext(), vec[9 - i]);
		expect(!vec[9 - i]);
	}
}

TEST("Insert and erase randomly")
{
	Coll coll("test");
	std::vector<EntityRef> vec;

	uint32_t rand = 0;
	for (int i = 0; i < 100; ++i) {
		rand = Swan::random(rand);
		if (vec.size() >= 100 || (vec.size() > 0 && rand % 2 == 0)) {
			rand = Swan::random(rand);
			size_t index = rand % vec.size();
			expect(vec[index]);
			coll.erase(nullContext(), vec[index]);
			expect(!vec[index]);
			vec[index] = vec.back();
			vec.pop_back();
		} else if (vec.size() == 0 || rand % 2 == 1) {
			vec.push_back(coll.spawn(nullContext()));
		}
	}
}
