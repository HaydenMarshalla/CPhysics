#pragma once

#include "Contact.h"

// Moves two overlapping bodies apart, the lighter one further.
// allowance: overlap that is left alone, which stops resting bodies jittering.
// fraction: how much of the remaining overlap to remove, from 0 to 1.
void correctOverlap(const Contact& contact, real allowance, real fraction);
