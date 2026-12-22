#include "CPhysics/OverlapCorrection.h"

void correctOverlap(const Contact& contact, real allowance, real fraction)
{
	Body* a = contact.bodyA;
	Body* b = contact.bodyB;

	const real excessOverlap = contact.penetration - allowance;
	if (excessOverlap <= 0.0f) {
		return;
	}

	const real totalInvMass = a->invMass + b->invMass;
	if (totalInvMass == 0.0f) {
		return;
	}

	const Vectors2D correction = contact.normal * ((excessOverlap * fraction) / totalInvMass);
	a->position -= correction * a->invMass;
	b->position += correction * b->invMass;
}
