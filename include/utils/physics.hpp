#pragma once

#include <box2d/box2d.h>

float bodyAngle(b2BodyId body);
float shapeMass(b2ShapeId id);
/*
 * return: reduced mass of hit event shapes
 */
float hitReducedMass(const b2ContactHitEvent &event);

b2BodyType shapeBodyType(b2ShapeId s);
