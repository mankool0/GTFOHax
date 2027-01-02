// Generated C++ file by Il2CppInspector - http://www.djkaty.com - https://github.com/djkaty
// IL2CPP application initializer

#include "pch-il2cpp.h"

#include "il2cpp-appdata.h"
#include "il2cpp-init.h"
#include "helpers.h"

// IL2CPP APIs
#define DO_API(r, n, p) r (*n) p
#include "il2cpp-api-functions.h"
#undef DO_API

// The pointers below are statically initialized to their offset from the IL2CPP module base and placed in
// their own section, so init_il2cpp() can relocate them in a loop. Assigning them one by one instead makes
// a function with over 200k statements, which takes GCC up to half an hour to optimize.
// The linker sorts the parts of the section by the name after the '$'.
// This file must be built without link-time optimization (/GL, -flto). It would see that nothing assigns the
// pointers by name and use the offsets as constants, so calls would miss the module base and crash.
#ifdef _MSC_VER
#pragma section(".il2cpp$a", read, write)
#pragma section(".il2cpp$m", read, write)
#pragma section(".il2cpp$z", read, write)
#define IL2CPP_SECTION(s) __declspec(allocate(s))
#else
#define IL2CPP_SECTION(s) __attribute__((section(s)))
#endif

IL2CPP_SECTION(".il2cpp$a") uintptr_t il2cppPointersBegin = 0;
IL2CPP_SECTION(".il2cpp$z") uintptr_t il2cppPointersEnd = 0;

// Application-specific functions
#define DO_APP_FUNC(a, r, n, p) IL2CPP_SECTION(".il2cpp$m") r (*n) p = (r (*) p)(uintptr_t)(a)
#define DO_APP_FUNC_METHODINFO(a, n) IL2CPP_SECTION(".il2cpp$m") struct MethodInfo ** n = (struct MethodInfo **)(uintptr_t)(a)
namespace app {
#include "il2cpp-functions.h"
}
#undef DO_APP_FUNC
#undef DO_APP_FUNC_METHODINFO

// TypeInfo pointers
#define DO_TYPEDEF(a, n) IL2CPP_SECTION(".il2cpp$m") n ## __Class** n ## __TypeInfo = (n ## __Class**)(uintptr_t)(a)
namespace app {
#include "il2cpp-types-ptr.h"
}
#undef DO_TYPEDEF

// IL2CPP application initializer
void init_il2cpp()
{
	// Get base address of IL2CPP module
	uintptr_t baseAddress = il2cppi_get_base_address();

	using namespace app;

	// Define IL2CPP API function addresses
	#define DO_API(r, n, p) n = (r (*) p)(baseAddress + n ## _ptr)
	#include "il2cpp-api-functions.h"
	#undef DO_API

	// Relocate the function and TypeInfo pointers. Zeros are padding added by the linker.
	// The end is read through a volatile, or GCC 13 and 14 assume that a pointer into one variable never reaches
	// another one. They drop the check then, and the loop runs into read-only memory.
	volatile uintptr_t* volatile end = &il2cppPointersEnd;
	for (volatile uintptr_t* ptr = &il2cppPointersBegin; ptr != end; ptr++)
	{
		if (*ptr != 0)
			*ptr += baseAddress;
	}
}
