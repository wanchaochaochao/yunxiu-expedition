#pragma once
#include "skeleton/skeleton.hpp"

// Internal handle shared by the ABI and native motion producers. The public
// C interface keeps cm_instance opaque.
struct cm_instance { character::CharacterInstance actor; };
