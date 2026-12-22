#pragma once

#include "Contact.h"

// Changes the velocities of two touching bodies so they bounce and rub against
// each other. Does nothing if they are already moving apart.
void applyCollisionImpulse(const Contact& contact);
