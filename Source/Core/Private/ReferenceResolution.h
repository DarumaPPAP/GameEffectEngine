#pragma once
#include "DocumentValidation.h"

namespace GEE::Core::Private
{
	bool IsValidId(const std::string& Id);
	std::expected<void, FValidationError> ResolveReferences(const FEffectDocument& Document);
}
