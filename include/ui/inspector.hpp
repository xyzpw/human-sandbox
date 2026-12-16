#pragma once

#include <raylib.h>
#include <sstream>
#include "physics/rigidbody.hpp"
#include "world.hpp"

struct Inspector {
	Rectangle window;
	Color color = {0, 0, 0, 128};
	bool is_open = false;
	std::stringstream stream;

	int target_id;
	int body_part_index;

	float update_timer;

	void inspect(World &world, Rigidbody *rb);
	void close();

	void update(World &world);

	void draw() const;
};
