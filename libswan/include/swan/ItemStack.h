#pragma once

#include "KeyValueStore.h"
#include "swan.capnp.h"
#include <optional>
#include <string_view>
#include <memory>

namespace Swan {

struct Context;
struct Item;

class ItemStack {
public:
	ItemStack(Item *item, int count): item_(item), count_(count)
	{
		// We don't want a "partially empty" state.
		if (item == nullptr || count == 0) {
			item_ = nullptr;
			count_ = 0;
		}
	}

	ItemStack(Item *item, int count, std::shared_ptr<KeyValueStore> attrs): ItemStack(item, count)
	{
		if (!empty()) {
			attrs_ = std::move(attrs);
		}
	}

	ItemStack(): item_(nullptr), count_(0)
	{}

	Item *item() const
	{
		return item_;
	}

	int count() const
	{
		return count_;
	}

	bool empty() const
	{
		return item_ == nullptr;
	}

	int maxStack() const;
	bool full() const;

	std::string_view displayName() const;

	// Insert as much of 'st' as possible, returning the leftovers
	ItemStack insert(ItemStack st);

	// Remove 'count' items from the stack, returning the removed items
	ItemStack take(int count);

	void clear()
	{
		item_ = nullptr;
		count_ = 0;
		attrs_.reset();
	}

	void serialize(proto::ItemStack::Builder w);
	void deserialize(const Context &ctx, proto::ItemStack::Reader r);

	operator bool() const
	{
		return !empty();
	}

	friend bool operator==(const ItemStack &a, const ItemStack &b)
	{
		if (a.empty() && b.empty()) {
			return true;
		}

		return a.item() == b.item() && a.count() == b.count();
	}

	bool hasAttrs() const { return attrs_.get(); }
	void clearAttrs() { attrs_.reset(); }

	std::optional<std::string_view> attr(std::string_view key);
	std::optional<int> attrInt(std::string_view key);
	std::optional<std::pair<int, int>> attrFraction(std::string_view key);

	void clearAttr(std::string_view key);
	void setAttr(std::string_view key, std::string val);
	void setAttrInt(std::string_view key, int val);
	void setAttrFraction(std::string_view key, std::pair<int, int> val);

	const KeyValueStore *attrsPtr()
	{
		return attrs_.get();
	}

private:
	std::shared_ptr<KeyValueStore> &ensureAttrs();

	Item *item_;
	int count_;
	std::shared_ptr<KeyValueStore> attrs_;
};

}
