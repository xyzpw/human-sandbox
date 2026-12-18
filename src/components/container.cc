#include "components/container.hpp"
#include <raylib.h>
#include <raymath.h>

void containerUpdateEqualize(Container &a, Container &b)
{
	if (a.isFull() && b.isFull())
		return;

	float dt = GetFrameTime();
	float avg = 0.5f * (a.volume + b.volume);

	float da = (avg - a.volume) * a.transfer_rate * dt;
	float db = (avg - b.volume) * b.transfer_rate * dt;
	a.volume = Clamp(a.volume + da, 0, a.volume_max);
	b.volume = Clamp(b.volume + db, 0, b.volume_max);
}
