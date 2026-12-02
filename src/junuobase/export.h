#pragma once

#if defined(_WIN32)
#if defined(JUNUOBASE_BUILD)
#define JUNUOBASE_API __declspec(dllexport)
#else
#define JUNUOBASE_API __declspec(dllimport)
#endif
#else
#define JUNUOBASE_API
#endif