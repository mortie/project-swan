#include "KeyValueStore.h"

#include "lib/test.h"
#include "swan/log.h"
#include <string_view>

using namespace Swan;

TEST("Parse")
{
	auto kvs = KeyValueStore::parse(
		"foo=bar;hello=world;equals\\=sign=this\\;and\\;that");
	expecteq(kvs.get("foo"), std::optional("bar"));
	expecteq(kvs.get("hello"), std::optional("world"));
	expecteq(kvs.get("equals=sign"), std::optional("this;and;that"));
}

TEST("Serialize")
{
	auto kvs = KeyValueStore::parse(
		"foo=bar;hello=world;equals\\=sign=this\\;and\\;that");

	std::string out;
	kvs.serialize(out);
	expecteq(out, "equals\\=sign=this\\;and\\;that;foo=bar;hello=world");
}

TEST("Integers")
{
	KeyValueStore kvs;

	kvs.setInt("one hundred", 100);
	expecteq(kvs.get("one hundred"), std::optional("100"));
	expecteq(kvs.getInt("one hundred"), std::optional(100));

	kvs.setInt("lots", 123456789);
	expecteq(kvs.get("lots"), std::optional("123456789"));
	expecteq(kvs.getInt("lots"), std::optional(123456789));

	kvs.setInt("minus three", -3);
	expecteq(kvs.get("minus three"), std::optional("-3"));
	expecteq(kvs.getInt("minus three"), std::optional(-3));
}

TEST("Fractions")
{
	KeyValueStore kvs;

	kvs.setFraction("one tenth", {1, 10});
	expecteq(kvs.get("one tenth"), std::optional("1/10"));
	expecteq(kvs.getFraction("one tenth"), std::optional(std::pair{1, 10}));

	kvs.setFraction("negatives", {-72, -958});
	expecteq(kvs.get("negatives"), std::optional("-72/-958"));
	expecteq(kvs.getFraction("negatives"), std::optional(std::pair{-72, -958}));
}
