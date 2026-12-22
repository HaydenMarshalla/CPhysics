#include "CPhysics/CollisionResponse.h"

#include <cmath>

// Impacts slower than this do not bounce, which stops resting bodies jittering.
static const real MIN_BOUNCE_SPEED = 1.0f;
// Pushes and slides smaller than these get no friction, for the same reason.
static const real MIN_FRICTION_NORMAL_IMPULSE = 0.01f;
static const real MIN_SLIDE_SPEED = 0.001f;

namespace {
// Velocity of B relative to A at the contact point, including spin.
// Equation from the GDC talk on Box2D Lite.
Vectors2D relativeVelocityAt(const Body* a, const Body* b, const Vectors2D& armA, const Vectors2D& armB)
{
	return (b->velocity + crossProduct(armB, b->angularVelocity)) - a->velocity - crossProduct(armA, a->angularVelocity);
}

// How easily the pair is pushed apart along a direction. Pushing off-centre also
// spins the bodies, so this includes inertia as well as mass.
real inverseMassAlong(const Vectors2D& direction, const Body* a, const Body* b, const Vectors2D& armA, const Vectors2D& armB)
{
	const real leverA = crossProduct(armA, direction);
	const real leverB = crossProduct(armB, direction);
	return a->invMass + b->invMass + (leverA * leverA) * a->invI + (leverB * leverB) * b->invI;
}

// Pushes B with the impulse and A equally hard the opposite way.
void applyOppositeImpulses(Body* a, Body* b, const Vectors2D& impulse, const Vectors2D& armA, const Vectors2D& armB)
{
	b->applyLinearImpulse(impulse, armB);
	a->applyLinearImpulse(-impulse, armA);
}

// Stops the bodies moving into each other. Returns the size of the push, or zero if none was needed.
real applyBounce(const Contact& contact, const Vectors2D& armA, const Vectors2D& armB)
{
	Body* a = contact.bodyA;
	Body* b = contact.bodyB;

	const real inverseMass = inverseMassAlong(contact.normal, a, b, armA, armB);
	if (inverseMass <= EPSILON) {
		return 0.0f;
	}

	// Negative means moving together, positive means moving apart.
	const real separatingSpeed = dotProduct(relativeVelocityAt(a, b, armA, armB), contact.normal);
	if (separatingSpeed >= 0.0f) {
		return 0.0f;
	}

	const real restitution = std::abs(separatingSpeed) < MIN_BOUNCE_SPEED ? 0.0f : contact.restitution;
	const real normalImpulse = -(restitution + 1.0f) * separatingSpeed / inverseMass;

	applyOppositeImpulses(a, b, contact.normal * normalImpulse, armA, armB);
	return normalImpulse;
}

// Resists sliding along the surface. The harder the bodies press together, the
// more friction is available.
void applyFriction(const Contact& contact, real normalImpulse, const Vectors2D& armA, const Vectors2D& armB)
{
	Body* a = contact.bodyA;
	Body* b = contact.bodyB;

	if (normalImpulse < MIN_FRICTION_NORMAL_IMPULSE) {
		return;
	}

	// Remove the part of the velocity along the normal, leaving only the slide.
	const Vectors2D relativeVelocity = relativeVelocityAt(a, b, armA, armB);
	Vectors2D slideDirection = relativeVelocity + contact.normal * -dotProduct(relativeVelocity, contact.normal);
	const real slideSpeed = slideDirection.len();
	if (slideSpeed < MIN_SLIDE_SPEED) {
		return;
	}
	slideDirection *= (1.0f / slideSpeed);

	const real inverseMass = inverseMassAlong(slideDirection, a, b, armA, armB);
	if (inverseMass <= EPSILON) {
		return;
	}

	// The impulse that would stop the slide completely.
	real frictionImpulse = -slideSpeed / inverseMass;
	if (std::abs(frictionImpulse) >= normalImpulse * contact.staticFriction) {
		// Static friction cannot hold it, so the surfaces slip and dynamic friction only slows them.
		frictionImpulse = -normalImpulse * contact.dynamicFriction;
	}

	applyOppositeImpulses(a, b, slideDirection * frictionImpulse, armA, armB);
}
}

void applyCollisionImpulse(const Contact& contact)
{
	// From each body's centre to the contact point.
	const Vectors2D armA = contact.point - contact.bodyA->position;
	const Vectors2D armB = contact.point - contact.bodyB->position;

	const real normalImpulse = applyBounce(contact, armA, armB);
	applyFriction(contact, normalImpulse, armA, armB);
}
