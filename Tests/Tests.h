#pragma once
#include "EffectDocument.h"
#include <filesystem>
#include <string_view>

namespace GEE::Tests
{
	void Check(bool bPassed, std::string_view Name);
	void TestValidation(const Core::FEffectDocument& Hit);
	void TestSimulation(const std::filesystem::path& Root, bool bReference);
	void TestEditing(const std::filesystem::path& Root);
	void TestDocumentIO(const std::filesystem::path& Root);
}
