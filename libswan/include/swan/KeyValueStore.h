#pragma once

#include <optional>
#include <swan/HashMap.h>

namespace Swan {

class KeyValueStore {
public:
	KeyValueStore() = default;
	KeyValueStore(HashMap<std::string> map): store_(std::move(map)) {}

	static KeyValueStore parse(std::string_view s);

	bool empty() const { return store_.empty(); }
	void clear() { store_.clear(); }
	void clear(std::string_view key);

	void set(std::string_view key, std::string value);
	void setInt(std::string_view key, int value);
	void setFraction(std::string_view key, std::pair<int, int> value);

	std::optional<std::string_view> get(std::string_view key) const;
	std::optional<int> getInt(std::string_view key) const;
	std::optional<std::pair<int, int>> getFraction(std::string_view key) const;

	void serialize(std::string &out) const;

private:
	HashMap<std::string> store_;
};

}
