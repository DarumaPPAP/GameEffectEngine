#pragma once
#include "DocumentIO.h"
#include <expected>
#include <string>

namespace GEE::Persistence::Private
{
	std::expected<Core::FEffectDocument, FDocumentError> ReadDocumentJson(const std::string& Bytes);
	std::expected<std::string, FDocumentError> WriteDocumentJson(const Core::FEffectDocument& Document);
}
