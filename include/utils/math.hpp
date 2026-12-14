#pragma once

#include <raylib.h>
#include <box2d/box2d.h>

float clamp01(float f);
/*
 * inverse lerp
 *
 * return: normalized position between start and end values
 */
float inverseLerp(float a, float b, float val);

/*
 * check if a value is greater than 0 and less than 1
 */
bool isOpenUnitInterval(float f);

/*
 * raise @x to @y power
 *
 * Use this if the exponent is a whole number
 */
float powfi(float x, int y);

/*
 * hill equation
 * @mid: midpoint
 * @coeff: hill coefficient
 */
float hillEquation(float val, float mid, float coeff);

float randFloat();

b2Vec2 vecToB2(Vector2 v);
Vector2 b2ToVec(b2Vec2 v);

inline b2Vec2 operator/(b2Vec2 v, float f) { return {v.x / f, v.y / f}; }
