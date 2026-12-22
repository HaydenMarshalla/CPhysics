#include "CPhysics/CollisionDetection.h"

#include "CPhysics/Circle.h"
#include "CPhysics/Polygon.h"

// When both polygons are almost equally good choices of reference, prefer the
// first, so the choice does not flip back and forth between frames.
static const real BIAS_RELATIVE = 0.95f;
static const real BIAS_ABSOLUTE = 0.01f;

namespace {
Vectors2D toWorld(const Polygon* polygon, const Vectors2D& localPoint)
{
	return polygon->rotation * localPoint + polygon->body->position;
}

unsigned int nextVertex(const Polygon* polygon, unsigned int index)
{
	return index + 1 == polygon->getVertexCount() ? 0 : index + 1;
}

// ---- Circle against circle --------------------------------------------------

bool circleVsCircle(Contact& contact, const Circle* circleA, const Circle* circleB)
{
	const Vectors2D centreA = contact.bodyA->position;
	Vectors2D aToB = contact.bodyB->position - centreA;

	const real distance = aToB.len();
	const real combinedRadius = circleA->getRadius() + circleB->getRadius();
	if (distance >= combinedRadius) {
		return false;
	}

	if (distance == 0.0f) {
		// Same centre, so there is no direction between them: pick one.
		contact.normal = Vectors2D(0.0f, 1.0f);
		contact.point = centreA;
		contact.penetration = combinedRadius;
		return true;
	}

	aToB.Normalize();
	contact.normal = aToB;
	contact.point = (aToB * circleA->getRadius()) + centreA;
	contact.penetration = combinedRadius - distance;
	return true;
}

// ---- Circle against polygon -------------------------------------------------

bool circleVsCorner(Contact& contact, const Circle* circle, const Polygon* polygon,
	const Vectors2D& localCentre, const Vectors2D& corner)
{
	const real distanceToCorner = distance(localCentre, corner);
	if (distanceToCorner >= circle->getRadius()) {
		return false;
	}

	Vectors2D circleToCorner = polygon->rotation * (corner - localCentre);
	circleToCorner.Normalize();

	contact.normal = circleToCorner;
	contact.point = toWorld(polygon, corner);
	contact.penetration = circle->getRadius() - distanceToCorner;
	return true;
}

// Sets a normal that points from the circle to the polygon.
bool circleVsPolygon(Contact& contact, const Circle* circle, const Polygon* polygon)
{
	// Work in the polygon's own space, where it is not rotated.
	const Vectors2D localCentre = polygon->rotation.Transpose() * (circle->body->position - polygon->body->position);

	// Find the face the circle is furthest outside of (or least inside).
	real faceDistance = -FLT_MAX;
	unsigned int face = 0;
	for (unsigned int i = 0; i < polygon->getVertexCount(); i++) {
		const real distanceFromFace = dotProduct(polygon->getNormals()[i], localCentre - polygon->getVertices()[i]);

		// A gap along any face means they cannot be touching.
		if (distanceFromFace > circle->getRadius()) {
			return false;
		}
		if (distanceFromFace > faceDistance) {
			faceDistance = distanceFromFace;
			face = i;
		}
	}

	// The nearest part of that face is one of its two corners or the edge between them.
	const Vectors2D start = polygon->getVertices()[face];
	const Vectors2D end = polygon->getVertices()[nextVertex(polygon, face)];
	if (dotProduct(localCentre - start, end - start) <= 0.0f) {
		return circleVsCorner(contact, circle, polygon, localCentre, start);
	}
	if (dotProduct(localCentre - end, start - end) <= 0.0f) {
		return circleVsCorner(contact, circle, polygon, localCentre, end);
	}
	if (faceDistance >= circle->getRadius()) {
		return false;
	}

	contact.normal = -(polygon->rotation * polygon->getNormals()[face]);
	contact.point = circle->body->position + contact.normal * circle->getRadius();
	contact.penetration = circle->getRadius() - faceDistance;
	return true;
}

// ---- Polygon against polygon ------------------------------------------------
//
// Uses the separating axis theorem: two convex shapes are apart exactly when a
// straight line fits between them, and it is enough to try the line along each face.

struct FaceSeparation {
	// Gap between the shapes along the face's normal. Negative means they overlap.
	real distance = -FLT_MAX;
	unsigned int face = 0;
};

// Finds the face of one polygon that comes closest to separating it from the other.
FaceSeparation findBestSeparatingFace(const Polygon* polygon, const Polygon* other)
{
	FaceSeparation best;
	const Matrix2D worldToOther = other->rotation.Transpose();
	const Vectors2D offset = polygon->body->position - other->body->position;

	for (unsigned int i = 0; i < polygon->getVertexCount(); i++) {
		// Work in the other polygon's own space, where it is not rotated.
		const Vectors2D normal = worldToOther * (polygon->rotation * polygon->getNormals()[i]);

		// The other polygon's vertex that reaches furthest behind this face.
		real deepestProjection = FLT_MAX;
		Vectors2D deepestVertex;
		for (const Vectors2D& vertex : other->getVertices()) {
			const real projection = dotProduct(vertex, normal);
			if (projection < deepestProjection) {
				deepestProjection = projection;
				deepestVertex = vertex;
			}
		}

		const Vectors2D pointOnFace = worldToOther * ((polygon->rotation * polygon->getVertices()[i]) + offset);
		const real distance = dotProduct(normal, deepestVertex - pointOnFace);
		if (distance > best.distance) {
			best.distance = distance;
			best.face = i;
		}
	}
	return best;
}

bool preferFirst(real first, real second)
{
	return first >= second * BIAS_RELATIVE + first * BIAS_ABSOLUTE;
}

// Finds the face that points most directly against a direction given in world space.
unsigned int findOpposingFace(const Polygon* polygon, const Vectors2D& direction)
{
	const Vectors2D localDirection = polygon->rotation.Transpose() * direction;

	unsigned int opposingFace = 0;
	real lowestDot = FLT_MAX;
	for (unsigned int i = 0; i < polygon->getVertexCount(); i++) {
		const real dot = dotProduct(localDirection, polygon->getNormals()[i]);
		if (dot < lowestDot) {
			lowestDot = dot;
			opposingFace = i;
		}
	}
	return opposingFace;
}

// Cuts off the part of a line segment lying beyond a boundary line.
// Returns false if fewer than two points are left.
bool clipSegment(Vectors2D (&segment)[2], const Vectors2D& boundaryNormal, real boundaryOffset)
{
	const Vectors2D start = segment[0];
	const Vectors2D end = segment[1];
	const real startDistance = dotProduct(boundaryNormal, start) - boundaryOffset;
	const real endDistance = dotProduct(boundaryNormal, end) - boundaryOffset;

	int kept = 0;
	if (startDistance <= 0.0f) segment[kept++] = start;
	if (endDistance <= 0.0f) segment[kept++] = end;

	// One end on each side: replace the outside one with the crossing point.
	if (startDistance * endDistance < 0.0f) {
		const real fraction = startDistance / (startDistance - endDistance);
		segment[kept++] = start + fraction * (end - start);
	}
	return kept == 2;
}

bool polygonVsPolygon(Contact& contact, const Polygon* polygonA, const Polygon* polygonB)
{
	const FaceSeparation separationA = findBestSeparatingFace(polygonA, polygonB);
	if (separationA.distance >= 0.0f) {
		return false;
	}
	const FaceSeparation separationB = findBestSeparatingFace(polygonB, polygonA);
	if (separationB.distance >= 0.0f) {
		return false;
	}

	// The reference face is the surface being hit. The incident face, on the other
	// polygon, is the one hitting it.
	const bool referenceIsA = preferFirst(separationA.distance, separationB.distance);
	const Polygon* reference = referenceIsA ? polygonA : polygonB;
	const Polygon* incident = referenceIsA ? polygonB : polygonA;
	const unsigned int referenceFace = referenceIsA ? separationA.face : separationB.face;
	const unsigned int incidentFace = findOpposingFace(incident, reference->rotation * reference->getNormals()[referenceFace]);

	const Vectors2D referenceStart = toWorld(reference, reference->getVertices()[referenceFace]);
	const Vectors2D referenceEnd = toWorld(reference, reference->getVertices()[nextVertex(reference, referenceFace)]);
	Vectors2D incidentSegment[2] = {
		toWorld(incident, incident->getVertices()[incidentFace]),
		toWorld(incident, incident->getVertices()[nextVertex(incident, incidentFace)])
	};

	// Trim the incident face to the part directly over the reference face.
	Vectors2D along = referenceEnd - referenceStart;
	along.Normalize();
	if (!clipSegment(incidentSegment, -along, -dotProduct(along, referenceStart)) ||
		!clipSegment(incidentSegment, along, dotProduct(along, referenceEnd))) {
		return false;
	}

	// Of what is left, only points behind the reference face are touching.
	const Vectors2D outward = -along.normal();
	Vectors2D touching[2];
	real totalPenetration = 0.0f;
	int touchingCount = 0;
	for (const Vectors2D& point : incidentSegment) {
		const real separation = dotProduct(outward, point) - dotProduct(outward, referenceStart);
		if (separation <= 0.0f) {
			touching[touchingCount++] = point;
			totalPenetration += -separation;
		}
	}

	// Two touching points are merged into their midpoint, so a flat edge rests on a
	// single point. Simple, but it is the main reason tall stacks are not very stable.
	if (touchingCount == 1) {
		contact.point = touching[0];
		contact.penetration = totalPenetration;
	}
	else {
		contact.point = (touching[1] + touching[0]) * 0.5f;
		contact.penetration = totalPenetration / 2;
	}
	contact.normal = referenceIsA ? outward : -outward;
	return true;
}
}

std::optional<Contact> findContact(Body* a, Body* b)
{
	const bool aIsCircle = a->shape->getType() == Shape::eCircle;
	const bool bIsCircle = b->shape->getType() == Shape::eCircle;

	Contact contact(a, b);
	bool touching = false;

	if (aIsCircle && bIsCircle) {
		touching = circleVsCircle(contact, static_cast<Circle*>(a->shape.get()), static_cast<Circle*>(b->shape.get()));
	}
	else if (aIsCircle) {
		touching = circleVsPolygon(contact, static_cast<Circle*>(a->shape.get()), static_cast<Polygon*>(b->shape.get()));
	}
	else if (bIsCircle) {
		touching = circleVsPolygon(contact, static_cast<Circle*>(b->shape.get()), static_cast<Polygon*>(a->shape.get()));
		// That normal points from the circle (B) to the polygon (A), so turn it round.
		contact.normal.negative();
	}
	else {
		touching = polygonVsPolygon(contact, static_cast<Polygon*>(a->shape.get()), static_cast<Polygon*>(b->shape.get()));
	}

	if (!touching) {
		return std::nullopt;
	}
	return contact;
}
