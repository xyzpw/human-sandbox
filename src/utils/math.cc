#include "utils/math.hpp"
#include <raylib.h>
#include <raymath.h>
#include <box2d/box2d.h>

float clamp01(float f)
{
	return Clamp(f, 0, 1);
}

float inverseLerp(float a, float b, float val)
{
	float ret = (val - a) / (b - a);
	return clamp01(ret);
}

bool isOpenUnitInterval(float f)
{
	return f > 0 && f < 1;
}

float powfi(float x, int y)
{
	if (y < 0) {
		x = 1 / x;
		y = -y;
	}

	float ret = 1;
	while (y > 0) {
		if (y & 1)
			ret *= x;

		x *= x;
		y >>= 1;
	}

	return ret;
}

float hillEquation(float val, float mid, float coeff)
{
	int coeff_int = coeff;
	if (FloatEquals(coeff, coeff_int))
		return 1 / (1 + powfi(mid / val, coeff_int));

	return 1 / (1 + std::powf(mid / val, coeff));
}

float randFloat()
{
	return 1e-6f * GetRandomValue(0, 1e+6f);
}

b2Vec2 vecToB2(Vector2 v)
{
	return (b2Vec2){v.x, -v.y};
}

Vector2 b2ToVec(b2Vec2 v)
{
	return (Vector2){v.x, -v.y};
}
