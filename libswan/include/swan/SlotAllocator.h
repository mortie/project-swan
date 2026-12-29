#pragma once

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>
#include <memory>

namespace Swan {
namespace SlotAllocatorDetail {

// -Wchanges-meaning triggers every time we do something like
// using Iterator = Iterator<T>.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpragmas"
#pragma GCC diagnostic ignored "-Wunknown-warning-option"
#pragma GCC diagnostic ignored "-Wchanges-meaning"

using Index = uint32_t;
constexpr Index NULL_INDEX = ~(Index)0;

template<typename T>
struct DefaultEntry {
	union Data {
		Data() {}
		~Data() {}
		T value;
	};

	Data data;

	template<typename ...Args>
	void create(Args &&...args) { new (&data.value) T(std::forward<Args>(args)...); }
	void destroy() { data.value.~T(); }
	T &get() { return data.value; }
};

constexpr size_t computeChunkSize(size_t entrySize)
{
	if (entrySize > 4 * 1024)  return 1;
	if (entrySize > 2 * 1024)  return 2;
	if (entrySize > 1 * 1024)  return 4;
	if (entrySize > 512)  return 8;
	if (entrySize > 256)  return 16;
	if (entrySize > 128)  return 32;
	return 64;
}

template<typename T>
struct DefaultSpec {
	static constexpr size_t CHUNK_SIZE = computeChunkSize(sizeof(T));
	using Entry = DefaultEntry<T>;
};

template<typename Entry>
struct Slot {
	Index prev;
	Index next;
	Entry entry;
};

template<typename T, typename Spec>
class SlotAllocator;

template<typename T, typename Spec>
class Iterator {
public:
	using Entry = Spec::Entry;

	Iterator(SlotAllocator<T, Spec> *alloc, Index index):
		alloc_(alloc),
		index_(index)
	{}

	Entry &operator*();
	Iterator &operator++();

	friend bool operator==(const Iterator &a, const Iterator &b)
	{
		return a.index_ == b.index_;
	}

private:
	SlotAllocator<T, Spec> *alloc_;
	Index index_;
};

template<typename T, typename Spec>
class SlotAllocator {
public:
	using Entry = Spec::Entry;
	using Iterator = Iterator<T, Spec>;

	template<typename ...Args>
	std::pair<Index, Entry *> alloc(Args &&...args);
	void erase(Index index);

	template<typename Func>
	std::pair<Index, Entry *> allocCustomInit(Func func);

	Entry *get(Index index) { return &getSlot(index)->entry; }
	T &getValue(Index index) { return getSlot(index)->entry.get(); }
	size_t size() { return size_; }

	Iterator begin() { return Iterator(this, used_); }
	Iterator end() { return Iterator(this, NULL_INDEX); }

	void clear();

	// This is kept since it can be useful when debugging slot allocator internals
#if 0
	void dump()
	{
		std::cerr << "<DUMP>\n";
		std::cerr << "used=" << used_ << ", free=" << free_ << '\n';
		std::cerr << "chunks=" << chunks_.size() << ", size=" << size() << '\n';

		std::cerr << "Used:\n";
		for (Index index = used_; index != NULL_INDEX;) {
			Slot *slot = getSlot(index);
			std::cerr << "* " << index << ": prev=" << slot->prev << ", next=" << slot->next <<'\n';
			assert(index != slot->next);
			index = slot->next;
		}

		std::cerr << "Free:\n";
		for (Index index = free_; index != NULL_INDEX;) {
			Slot *slot = getSlot(index);
			std::cerr << "* " << index << ": prev=" << slot->prev << ", next=" << slot->next <<'\n';
			assert(index != slot->next);
			index = slot->next;
		}
		std::cerr << "</DUMP>\n";
	}
#endif

private:
	using Slot = Slot<Entry>;
	using Chunk = std::array<Slot, Spec::CHUNK_SIZE>;

	void allocChunk();
	Slot *getSlot(Index index);

	std::vector<std::unique_ptr<Chunk>> chunks_;
	Index free_ = NULL_INDEX;
	Index used_ = NULL_INDEX;
	size_t size_ = 0;

	friend Iterator;
};

template<typename T, typename Spec>
Iterator<T, Spec>::Entry &
Iterator<T, Spec>::operator*()
{
	return *alloc_->get(index_);
}

template<typename T, typename Spec>
Iterator<T, Spec> &
Iterator<T, Spec>::operator++()
{
	index_ = alloc_->getSlot(index_)->next;
	return *this;
}

template<typename T, typename Spec>
template<typename ...Args>
std::pair<Index, typename SlotAllocator<T, Spec>::Entry *>
SlotAllocator<T, Spec>::alloc(Args &&...args)
{
	return allocCustomInit([&](Index index, Entry *entry) {
		entry->create(std::forward<Args>(args)...);
	});
}

template<typename T, typename Spec>
template<typename Func>
std::pair<Index, typename SlotAllocator<T, Spec>::Entry *>
SlotAllocator<T, Spec>::allocCustomInit(Func initFunc)
{
	if (free_ == NULL_INDEX) [[unlikely]] {
		allocChunk();
	}
	assert(free_ != NULL_INDEX);

	Index slotIndex = free_;
	Slot *slot = getSlot(slotIndex);
	assert(slot->prev == NULL_INDEX);

	// Call the constructor before modifying the data structure.
	// If this throws, we don't need to do anything,
	// the slot will just remain uninitialized.
	initFunc(slotIndex, &slot->entry);

	free_ = slot->next;
	if (free_ != NULL_INDEX) {
		getSlot(free_)->prev = NULL_INDEX;
	}

	slot->prev = NULL_INDEX;
	slot->next = used_;
	if (used_ != NULL_INDEX) {
		Slot *usedSlot = getSlot(used_);
		assert(usedSlot->prev == NULL_INDEX);
		usedSlot->prev = slotIndex;
	}
	used_ = slotIndex;

	size_ += 1;
	return {slotIndex, &slot->entry};
}

template<typename T, typename Spec>
void SlotAllocator<T, Spec>::erase(Index index)
{
	assert(index != NULL_INDEX);
	Slot *slot = getSlot(index);
	if (used_ == index) {
		used_ = slot->next;
	}
	if (slot->prev != NULL_INDEX) {
		getSlot(slot->prev)->next = slot->next;
	}
	if (slot->next != NULL_INDEX) {
		getSlot(slot->next)->prev = slot->prev;
	}

	if (free_ != NULL_INDEX) {
		getSlot(free_)->prev = index;
	}
	slot->prev = NULL_INDEX;
	slot->next = free_;
	free_ = index;

	slot->entry.destroy();
	size_ -= 1;
}

template<typename T, typename Spec>
void SlotAllocator<T, Spec>::clear()
{
	while (used_ != NULL_INDEX) {
		Index index = used_;
		Slot *slot = getSlot(index);
		slot->entry.destroy();
		used_ = slot->next;
		slot->prev = NULL_INDEX;
		slot->next = free_;
		if (free_ != NULL_INDEX) {
    		getSlot(free_)->prev = index;
		}
		free_ = index;
	}
	size_ = 0;
}

template<typename T, typename Spec>
void SlotAllocator<T, Spec>::allocChunk()
{
	assert(free_ == NULL_INDEX);

	Index base = chunks_.size() * Spec::CHUNK_SIZE;
	chunks_.push_back(std::make_unique<Chunk>());
	Chunk &chunk = *chunks_.back();
	for (Index i = 0; i < Spec::CHUNK_SIZE; ++i) {
		chunk[i].prev = base + i - 1;
		chunk[i].next = base + i + 1;
	}
	chunk[0].prev = NULL_INDEX;
	chunk[Spec::CHUNK_SIZE - 1].next = NULL_INDEX;
	free_ = base;
}

template<typename T, typename Spec>
SlotAllocator<T, Spec>::Slot *
SlotAllocator<T, Spec>::getSlot(Index index)
{
	assert(index != NULL_INDEX);
	Index chunk = index / Spec::CHUNK_SIZE;
	Index offset =  index % Spec::CHUNK_SIZE;
	return &(*chunks_[chunk])[offset];
}

#pragma GCC diagnostic pop

}

template<typename T, typename Spec = SlotAllocatorDetail::DefaultSpec<T>>
using SlotAllocator = SlotAllocatorDetail::SlotAllocator<T, Spec>;

}
