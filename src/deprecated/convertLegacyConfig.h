/*
 * Copyright (C) 2026 - David W. Durham
 *
 * This file is part of ReZound, an audio editing application.
 *
 * ReZound is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published
 * by the Free Software Foundation; either version 2 of the License,
 * or (at your option) any later version.
 *
 * ReZound is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA
 */

#ifndef __convertLegacyConfig_H__
#define __convertLegacyConfig_H__

#include "../../config/common.h"

#include <string>

#include <config/CDataTree.h>

/*
 * Everything in src/deprecated exists only to convert the files ReZound
 * wrote before 2026 (the .dat files in ~/.rezound, in CNestedDataFile's own format,
 * parsed with bison and flex) to JSON.  Once that's no longer needed, the
 * whole folder can be deleted, along with the bison and flex requirements.
 */

// Reads a file in the old format and returns its contents as a tree; throws if it can't be parsed.
//
// Scopes become objects; numbers, strings, true/false and {...} lists become
// JSON numbers, strings, bools and arrays.  Two kinds of value that the old
// format kept as strings become what they are now stored as: a graph node
// ("x|y") becomes {"x":x,"y":y}, and a string holding a whole nested scope
// (an LFO or plugin routing saved in a macro) becomes that scope.
const CDataTree convertLegacyConfigFile(const string &filename);

// the same for text in the old format
const CDataTree convertLegacyConfigString(const string &text);

// Moves the Qt frontend's settings in the registry from where older versions kept them to "Qt": from "Qt4",
// and from "FOX" (where the Qt frontend kept a few settings it had in common with the FOX one).  What else is
// under "FOX" (the FOX frontend's window sizes and splitter positions) is dropped.  A key already under "Qt"
// is kept.  Returns whether anything changed.
bool upgradeRegistryKeys(CDataTree &registry);

#endif
