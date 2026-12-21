#pragma once

#include <box2d/box2d.h>
#include <vector>

float bodyAngle(b2BodyId body);
float shapeMass(b2ShapeId id);
/*
 * return: reduced mass of hit event shapes
 */
float hitReducedMass(const b2ContactHitEvent &event);

b2BodyType shapeBodyType(b2ShapeId s);

/*
 * return: true if shape bodies @a and @b are touching
 */
bool shapeIsTouching(b2ShapeId a, b2ShapeId b);

b2Polygon vecMakeOffsetBox(b2Vec2 size, b2Vec2 offset, b2Rot rot);

/*
 * get the shape that is not equal to @current
 * @hit: hit event with @current shape
 *
 * If @current is not in @hit, the return will be invalid.
 */
b2ShapeId getHitOtherShape(b2ShapeId current, const b2ContactHitEvent &hit);

b2Vec2 centerOfMass(const std::vector<b2BodyId> &bodies);
