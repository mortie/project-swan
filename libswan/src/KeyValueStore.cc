#include "KeyValueStore.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace Swan {

KeyValueStore KeyValueStore::parse(std::string_view s)
{
	KeyValueStore kvs;

	std::string scratch;

	size_t index = 0;
	size_t len = s.size();

	auto readUntil = [&index, s, &scratch](char delim) {
		size_t len = s.size();
		while (index < len) {
			char ch = s[index];
			if (ch == delim) {
				break;
			}

			if (ch == '\\' && index + 1 < len) {
				scratch += s[index + 1];
				index += 2;
			} else {
				scratch += ch;
				index += 1;
			}
		}
	};

	while (index < len) {
		readUntil('=');
		std::string key = scratch;
		scratch.clear();
		index += 1; // Skip '='
		readUntil(';');
		std::string val = scratch;
		scratch.clear();
		index += 1; // Skip ';'

		kvs.store_[std::move(key)] = std::move(val);
	}

	return kvs;
}

void KeyValueStore::clear(std::string_view key)
{
	auto it = store_.find(key);
	if (it != store_.end()) {
		store_.erase(it);
	}
}

void KeyValueStore::set(std::string_view key, std::string value)
{
	auto it = store_.find(key);
	if (it != store_.end()) {
		it->second = std::move(value);
	} else {
		store_[std::string(key)] = std::move(value);
	}
}

void KeyValueStore::setInt(std::string_view key, int val)
{
	set(key, std::to_string(val));
}

void KeyValueStore::setFraction(std::string_view key, std::pair<int, int> val)
{
	std::string numer = std::to_string(val.first);
	std::string denom = std::to_string(val.second);
	std::string s;
	s.reserve(numer.size() + denom.size() + 1);
	s += numer;
	s += '/';
	s += denom;
	set(key, std::move(s));
}

std::optional<std::string_view> KeyValueStore::get(std::string_view key) const
{
	auto it = store_.find(key);
	if (it == store_.end()) {
		return std::nullopt;
	}

	return it->second;
}

std::optional<int> KeyValueStore::getInt(std::string_view key) const
{
	auto val = get(key);
	if (!val) {
		return std::nullopt;
	}

	if (val->empty()) {
		return std::nullopt;
	}

	char ch	= (*val)[0];
	if (ch != '-' && (ch < '0' || ch > '9')) {
		return std::nullopt;
	}

	// Values are stored as std::string, which are 0 terminated
	return std::atoi(val->data());
}

std::optional<std::pair<int, int>> KeyValueStore::getFraction(std::string_view key) const
{
	auto val = get(key);
	if (!val) {
		return std::nullopt;
	}

	if (val->size() > 63) {
		return std::nullopt;
	}

	auto slash = val->find('/');
	if (slash == std::string_view::npos) {
		return std::nullopt;
	}

	size_t numerLen = slash;
	size_t denomLen = val->length() - (slash + 1);
	if (numerLen == 0 || denomLen == 0) {
		return std::nullopt;
	}

	char buf[64];

	memcpy(buf, val->data(), numerLen);
	buf[numerLen] = '\0';
	int numer = atoi(buf);

	memcpy(buf, val->data() + slash + 1, denomLen);
	buf[denomLen] = '\0';
	int denom = atoi(buf);

	return std::pair{numer, denom};
}

void KeyValueStore::serialize(std::string &out) const
{
	std::vector<std::string_view> keys;
	for (auto &it: store_) {
		keys.push_back(it.first);
	}

	std::sort(keys.begin(), keys.end());

	auto write = [&out](std::string_view s) {
		bool needsEscape = false;
		for (char ch: s) {
			if (ch == '\\' || ch == ';' || ch == '=') {
				needsEscape = true;
				break;
			}
		}

		if (!needsEscape) {
			out.append(s);
			return;
		}

		for (char ch: s) {
			if (ch == '\\' || ch == ';' || ch == '=') {
				out += '\\';
			}
			out += ch;
		}
	};

	bool first = true;
	for (auto key: keys) {
		if (!first) {
			out += ';';
		}
		first = false;

		write(key);
		out += '=';
		auto it = store_.find(key);
		write(it->second);
	}
}

}
