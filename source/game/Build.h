// Which build this is. CI writes BuildStamp.h (commit and date) before compiling;
// a local build without it says "dev build".
#pragma once
#if defined(__has_include)
#if __has_include("BuildStamp.h")
#include "BuildStamp.h"
#endif
#endif
#ifndef PP_BUILD
#define PP_BUILD "dev build"
#endif
