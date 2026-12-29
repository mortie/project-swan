#include "SlotAllocator.h"

#include "lib/test.h"
#include <unordered_set>

using namespace Swan;

TEST("Insert and remove") {
	SlotAllocator<int> a;

	auto [index, entry] = a.alloc(123);
	expecteq(entry->get(), 123);
	expecteq(a.getValue(index), 123);
	expecteq(a.size(), 1);

	a.erase(index);
	expecteq(a.size(), 0);
}

TEST("Clear") {
	SlotAllocator<int> a;
	a.alloc(100);
	a.clear();

	expecteq(a.size(), 0);
	assert(a.begin() == a.end());
}

TEST("Iterate") {
	SlotAllocator<int> a;
	a.alloc(100);
	a.alloc(200);
	a.alloc(300);

	std::unordered_set expected{100, 200, 300};
	for (auto &entry: a) {
		expect(expected.contains(entry.get()));
		expected.erase(entry.get());
	}

	expecteq(expected.size(), 0);
}
