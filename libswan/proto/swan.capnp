@0x8e283591e1813af2;

using Cxx = import "/capnp/c++.capnp";
$Cxx.namespace("Swan::proto");

struct Vec2 {
	x @0 :Float32;
	y @1 :Float32;
}

struct Vec2i {
	x @0 :Int32;
	y @1 :Int32;
}

struct Color {
	r @0 :UInt8;
	g @1 :UInt8;
	b @2 :UInt8;
	a @3 :UInt8;
}

struct Direction {
	value @0 :UInt8;
}

struct DirectionSet {
	value @0 :UInt8;
}

struct EntityRef {
	collection @0 :Text;
	id @1 :UInt32;
}

struct ItemStack {
	item @0 :UInt16;
	count @1 :UInt8;
	attrs @2 :Text;
}

struct BasicPhysicsBody {
	pos @0 :Vec2;
	vel @1 :Vec2;
	onGround @2 :Bool;
}

struct BasicInventory {
	size @0 :UInt32;
	slots @1 :List(Slot);

	struct Slot {
		index @0 :UInt32;
		stack @1 :ItemStack;
	}
}

struct TileEntity {
	pos @0 :Vec2i;
}

struct World {
	# namesByID maps between item/tile names and Tile::ID values.
	# The index indicates the ID minus 2, the value indicates the name.
	# The "minus 2" is because ID 0 is always invalid
	# and ID 1 is always air.
	namesByID @0 :List(Text);

	planes @1 :List(WorldPlane);
	seed @2 :UInt32;

	# This stores data for all players.
	# The identifier "default" represents the current player
	# in a world created in single player
	playerData @3 :List(PlayerData);

	struct PlayerData {
		identifier @0 :Text;
		plane @1 :UInt16;
		collection @2 :Text;
		data @3 :Data;
	}
}

struct WorldPlane {
	worldGen @0 :Text;
	chunks @1 :List(Chunk);
	entitySystem @2 :EntitySystem;
	fluidSystem @3 :FluidSystem;
	worldGenData @4 :Data;
}

struct ChunkRLEData {
	tiles @0 :Data;
	background @1 :Data;
	fluid @2 :Data;
}

struct Chunk {
	pos @0 :Vec2i;
	compression @1 :Compression;
	data @2 :Data;

	enum Compression {
		none @0;
		gzip @1; # Unused
		rle @2;
	}
}

struct EntitySystem {
	collections @0 :List(Collection);
	tileEntities @1 :List(TileEntity);

	struct Collection {
		name @0 :Text;
		nextID @1 :UInt64;
		entities @2 :List(Entity);
	}

	struct Entity {
		id @0 :UInt64;
		data @1 :Data;
	}

	struct TileEntity {
		pos @0 :Vec2i;
		ref @1 :EntityRef;
	}
}

struct FluidSystem {
	updates @0 :List(Vec2i);
	particles @1 :List(Particle);

	struct Particle {
		pos @0 :Vec2;
		vel @1 :Vec2;
		id @2 :UInt8;
		remainingTime @3 :UInt8;
	}
}
