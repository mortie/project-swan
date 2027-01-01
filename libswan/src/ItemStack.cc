#include "ItemStack.h"

#include "Item.h"
#include "KeyValueStore.h"
#include "WorldData.h"

namespace Swan {

int ItemStack::maxStack() const
{
	if (empty()) {
		return 64;
	}

	if (hasAttrs()) {
		return 1;
	}

	return item()->maxStack;
}

bool ItemStack::full() const
{
	if (empty()) {
		return false;
	}

	return count_ >= item_->maxStack;
}

std::string_view ItemStack::displayName() const
{
	if (empty()) {
		return "";
	}

	if (attrs_) {
		if (auto name = attrs_->get("name")) {
			return *name;
		}
	}

	return item_->displayName;
}

ItemStack ItemStack::insert(ItemStack st)
{
	// If this is an empty item stack, just copy over st
	if (empty()) {
		item_ = st.item_;
		count_ = st.count_;
		attrs_ = std::move(st.attrs_);
		st.clear();
		return st;
	}

	if (hasAttrs() || st.hasAttrs()) {
		return st;
	}

	// If st is a stack of a different kind of item, we don't want it
	if (st.item_ != item_) {
		return st;
	}

	// Merge
	count_ += st.count_;
	if (count_ > item_->maxStack) {
		st.count_ = count_ - item_->maxStack;
		count_ = item_->maxStack;
	}
	else {
		st.count_ = 0;
		st.item_ = nullptr;
	}

	return st;
}

ItemStack ItemStack::take(int count)
{
	if (empty()) {
		return ItemStack();
	}

	if (count > count_) {
		count = count_;
	}

	std::shared_ptr<KeyValueStore> newAttrs;
	if (attrs_ && count == count_) {
		newAttrs = std::move(attrs_);
	} else if (attrs_) {
		newAttrs = std::make_shared<KeyValueStore>(*attrs_);
	}

	ItemStack newStack(item_, count);
	newStack.attrs_ = newAttrs;
	count_ -= count;
	if (count_ == 0) {
		item_ = nullptr;
	}


	return newStack;
}

void ItemStack::serialize(proto::ItemStack::Builder w)
{
	if (empty()) {
		return;
	}

	w.setCount(count_);
	w.setItem(item_->id);

	if (hasAttrs()) {
		std::string out;
		attrs_->serialize(out);
		if (!out.empty()) {
			w.setAttrs(out);
		}
	}
}

void ItemStack::deserialize(const Swan::Context &ctx, proto::ItemStack::Reader r)
{
	if (r.getItem() == 0) {
		count_ = 0;
		item_ = nullptr;
		return;
	}

	count_ = r.getCount();
	item_ = &ctx.world.getItemByID(r.getItem());

	if (r.hasAttrs() && r.getAttrs().cStr()[0]) {
		auto kvs = KeyValueStore::parse(r.getAttrs().cStr());
		if (!kvs.empty()) {
			attrs_ = std::make_shared<KeyValueStore>(std::move(kvs));
		}
	}
}

std::optional<std::string_view> ItemStack::attr(std::string_view key)
{
	if (!hasAttrs()) {
		return std::nullopt;
	}
	return attrs_->get(key);
}

std::optional<int> ItemStack::attrInt(std::string_view key)
{
	if (!hasAttrs()) {
		return std::nullopt;
	}
	return attrs_->getInt(key);
}

std::optional<std::pair<int, int>> ItemStack::attrFraction(std::string_view key)
{
	if (!hasAttrs()) {
		return std::nullopt;
	}
	return attrs_->getFraction(key);
}

void ItemStack::clearAttr(std::string_view key)
{
	if (!hasAttrs()) {
		return;
	}

	attrs_->clear(key);
	if (attrs_->empty()) {
		attrs_.reset();
	}
}

void ItemStack::setAttr(std::string_view key, std::string val)
{
	ensureAttrs()->set(key, std::move(val));
}

void ItemStack::setAttrInt(std::string_view key, int val)
{
	ensureAttrs()->setInt(key, val);
}

void ItemStack::setAttrFraction(std::string_view key, std::pair<int, int> val)
{
	ensureAttrs()->setFraction(key, val);
}

std::shared_ptr<KeyValueStore> &ItemStack::ensureAttrs()
{
	if (!hasAttrs()) {
		attrs_ = std::make_shared<KeyValueStore>();
	}
	return attrs_;
}

}
