// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026 Dietmar Planitzer
//

#ifndef Glob_h
#define Glob_h

#include "Value.h"
#include <stdbool.h>
#include <stddef.h>

struct VM;


// Finds the files whose path matches a pattern:
//
// *            any text within a name
// ?            a single character
// [a-z_]       a single character of the set
// [!a-z]       a single character that is not in the set. '^' is the same as '!'
// [[:digit:]]  a single character of a named class. Classes only know ASCII characters
// **           any number of directories, including none. This has to be a whole component of
//              the path. It is the same as '*' otherwise
// \            the next character has no special meaning
//
// A name that starts with a '.' only matches if the component of the pattern starts with a
// '.' too. A '[' without a ']' has no special meaning. A pattern that ends with a '/' only
// matches directories.


// The paths that match a pattern
typedef struct GlobMatches {
    Value* _Nullable    values;     // Strings
    size_t              count;
    size_t              capacity;
} GlobMatches;


extern void GlobMatches_Init(GlobMatches* _Nonnull self);
extern void GlobMatches_Deinit(GlobMatches* _Nonnull self);


// Adds the paths that match 'pattern' to 'matches'. The added paths are sorted and unique. A
// path that starts with a '-' gets a './' in front so that no command mistakes it for an
// option. A relative pattern starts at the directory of the VM.
//
// It is not an error if there is no match. A directory that we are not allowed to read is
// skipped. However EACCESS is returned if this has happened and there is no match. Other
// errors end the search. EINTERRUPTED is returned if the VM should stop.
extern int Glob_Find(struct VM* _Nonnull vm, const char* _Nonnull pattern, GlobMatches* _Nonnull matches);

// Returns false if the pattern has no wildcards, i.e. it is the path of a single file.
extern bool Glob_HasWildcard(const char* _Nonnull pattern);

// Turns text into a part of a pattern that only matches this text. The caller has to free
// the result. Text that isn't quoted keeps its wildcards. Only a '\' is escaped, because this
// is an ordinary character once the lexer has processed the escape sequences.
extern char* _Nonnull Glob_CopyEscaped(const char* _Nonnull text, bool isQuoted);

// Does the opposite of Glob_CopyEscaped() in place.
extern void Glob_RemoveEscapes(char* _Nonnull pattern);

// Returns true if the text 'name' matches the pattern with the length 'patternLength'. '/'
// and a '.' at the beginning are ordinary characters here.
extern bool Glob_MatchesName(const char* _Nonnull pattern, size_t patternLength, const char* _Nonnull name);

#endif  /* Glob_h */
