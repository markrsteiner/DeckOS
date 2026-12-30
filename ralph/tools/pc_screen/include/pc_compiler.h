// Pulled in before every file: the PC compiler's words for things the Cardputer's compiler has built in.
#pragma once
#define _ALLOW_KEYWORD_MACROS   // "asm" is defined away below
#define __attribute__(x)
#define __PRETTY_FUNCTION__ __FUNCSIG__
#define asm(x)
#define __restrict__
#define _CRT_SECURE_NO_WARNINGS
#define _CRT_DECLARE_NONSTDC_NAMES 0
#define _USE_MATH_DEFINES
#define NOMINMAX
#ifdef __cplusplus
#include <chrono>
#include <ctime>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#endif
