#include "Tests.h"
#include "DocumentIO.h"
#include <expected>
#include <exception>
#include <filesystem>
#include <iostream>
#include <random>
#include <string>
#include <string_view>

namespace GEE::Tests
{
	static int Executed = 0;
	static int Failed = 0;

	void Check(bool bPassed, std::string_view Name)
	{
		++Executed;
		if (!bPassed)
		{
			++Failed;
		}
		std::cout << (bPassed ? "[PASS] " : "[FAIL] ") << Name << '\n';
	}
}

#ifdef GEE_TEST_REPLACEMENT_BOUNDARY
int main()
#else
int main(int Count, char** Arguments)
#endif
{
	namespace FS = std::filesystem;
	try
	{
		const FS::path Root = FS::temp_directory_path() / ("GEE-" + std::to_string(std::random_device{}()));
		if (!FS::create_directory(Root))
		{
			return 1;
		}
		GEE::Tests::TestDocumentIO(Root);
#ifndef GEE_TEST_REPLACEMENT_BOUNDARY
		GEE::Tests::TestEditing(Root);
		GEE::Tests::TestSimulation(Root, Count == 2 && std::string_view(Arguments[1]) == "--reference");
#endif
		FS::remove_all(Root);
	}
	catch (const std::bad_expected_access<GEE::Persistence::FDocumentError>& Error)
	{
		std::cerr << Error.error().Location << " " << Error.error().Reason << '\n';
		return 1;
	}
	catch (const std::exception& Error)
	{
		std::cerr << Error.what() << '\n';
		return 1;
	}
	std::cout << "Executed " << GEE::Tests::Executed << ", failed " << GEE::Tests::Failed << '\n';
	return GEE::Tests::Executed > 0 && GEE::Tests::Failed == 0 ? 0 : 1;
}
