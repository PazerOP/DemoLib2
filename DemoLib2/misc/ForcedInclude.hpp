#pragma once

#include "misc/Breakpoints.hpp"
#include "misc/CompilerSettings.hpp"
#include "misc/ShorthandIntTypes.hpp"

#include <cinttypes>
#include <iosfwd>

#ifndef _MSC_VER
#include <strings.h>
#ifndef stricmp
#define stricmp strcasecmp
#endif
#ifndef _stricmp
#define _stricmp strcasecmp
#endif
#endif

#ifdef __OPTIMIZE__
#ifndef RELEASE
#define RELEASE __OPTIMIZE__
#endif
#else
#ifndef DEBUG
#define DEBUG 1
#endif
#endif