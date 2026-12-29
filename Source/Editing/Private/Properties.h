#pragma once
#include "Edit.h"

namespace GEE::Editing::Private
{
	bool IsLocked(std::span<const FLock> Locks, const Core::FLayerId& Target, std::string_view Property);
	std::optional<FProperty> FindProperty(const Core::FEffectLayer& Layer, std::string_view Id);
	void Assign(Core::FEffectLayer& Layer, std::string_view Id, const FValue& Value);
}
