#pragma once

#include "Contact.h"

#include <optional>

// Works out whether two bodies overlap and, if so, where and by how much.
// Only looks at the bodies; it never moves them.
std::optional<Contact> findContact(Body* a, Body* b);
