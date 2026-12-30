#pragma once

#include <raylib.h>
#include <raymath.h>

struct Container {
	float volume_max;
	float volume;
	float transfer_rate;

	void refill() { volume = volume_max; }

	bool isFull() const { return FloatEquals(volume, volume_max); }
	bool isEmpty() const { return FloatEquals(volume, 0); }
	float volumeFrac() const { return volume / volume_max; }
};

void containerUpdateEqualize(Container &src, Container &dst);
