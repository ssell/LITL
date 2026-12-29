#ifndef LITL_CORE_API_H__
#define LITL_CORE_API_H__

/**
 * LITL_API marks the functions that game modules and the editor may use when the engine is built as a DLL.
 * CMake defines LITL_API_EXPORT for the engine and LITL_API_IMPORT for everything that links to its DLL. A static build has neither.
 *
 * What to mark:
 *
 *   - Functions that are declared in a header and defined in a .cpp. Forgetting one is a linker error that names the function.
 *   - Private functions that are called by a template or an inline function in a header, as those are compiled into the game module.
 *
 * What not to mark:
 *
 *   - Templates and inline functions. Every module compiles its own copy.
 *   - Whole classes. That also exports inline and implicit members, and does not compile with a thread_local member.
 *   - Functions that take an Authority<T>, as only the engine can call them.
 *   - Functions whose address is used in a constexpr variable. The address of an imported function is not known at compile time.
 */
#if defined(_WIN32) && defined(LITL_API_EXPORT)
#define LITL_API __declspec(dllexport)
#elif defined(_WIN32) && defined(LITL_API_IMPORT)
#define LITL_API __declspec(dllimport)
#else
#define LITL_API
#endif

#endif
