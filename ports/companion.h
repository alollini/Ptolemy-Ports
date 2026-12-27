// SPDX-License-Identifier: GPL-2.0-or-later
// What SSS's sss/extfs_ad_core.h ("._" files, AppleDouble) asks before it.
#pragma once
#include <cstdint>
typedef uint8_t uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;
#ifndef FOURCC
#define FOURCC(a, b, c, d) ((uint32)(a) << 24 | (uint32)(b) << 16 | (uint32)(c) << 8 | (uint32)(d))
#endif
enum { fdType = 0, fdCreator = 4, fdFlags = 8, fdLocation = 10, kIsAlias = 0x8000, kIsInvisible = 0x4000, kHasBundle = 0x2000,
	kNameLocked = 0x1000, kIsStationery = 0x0800, kHasCustomIcon = 0x0400, kHasBeenInited = 0x0100 }; // Finder.h
#include "sss/extfs_ad_core.h"
