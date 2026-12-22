#pragma once

#include "Body.h"

#include <algorithm>

// Two bodies that are touching, and everything needed to push them apart again.
//
// Collision detection fills this in, then collision response and overlap
// correction read it. Those stages share nothing else.
struct Contact
{
	Contact(Body* a, Body* b) :
		bodyA(a),
		bodyB(b),
		staticFriction((a->staticFriction + b->staticFriction) / 2),
		dynamicFriction((a->dynamicFriction + b->dynamicFriction) / 2),
		restitution(std::min(a->restitution, b->restitution))
	{
	}

	Body* bodyA;
	Body* bodyB;

	// Where the bodies touch, in world space.
	Vectors2D point;
	// Unit vector pointing from bodyA towards bodyB.
	Vectors2D normal;
	// How far the bodies overlap along the normal.
	real penetration = 0.0f;

	// Surface properties of the pair, blended from both bodies.
	real staticFriction;
	real dynamicFriction;
	// Bounciness: 0 stops dead, 1 bounces back at full speed.
	real restitution;
};
