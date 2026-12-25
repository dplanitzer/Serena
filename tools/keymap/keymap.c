// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <clap.h>


// keymap is built together with the other host tools by tools/CMakeLists.txt.
// See tools/README.md.


// USB key scan code
typedef uint16_t    USBKeyCode;

// Largest size of a compiled key map. Offsets inside of a key map are 16 bit
#define kKeyMap_MaxSize 65535

typedef struct SourceLocation {
    int line;
    int column;
} SourceLocation;

// Longest possible identifier, including the trailing \0
#define kMaxIdentifierLength    16
typedef char    Identifier[kMaxIdentifierLength];


// Key Map Types:
// 0    -> big endian
typedef enum KeyMapType {
    kKeyMapType_0 = 0
} KeyMapType;

// Key (Range/Trap) Types:
// key(usb_key_code, char, char, char, char)    [unmodified, shift, alt, shift+alt]
// The compiler picks the smallest type that is able to hold all 4 characters.
// 0    -> ASCII, 8 bits per character
// 1    -> UTF-16, 16 bits per character (no surrogate pairs)
// 2    -> UTF-32, 32 bits per character
typedef enum KeyType {
    kKeyType_Ascii = 0,
    kKeyType_Utf16 = 1,
    kKeyType_Utf32 = 2
} KeyType;

// Number of characters per key
#define kCharsPerKey    4

// Size of a key trap in bytes
#define sizeofKeyTrap(__type) (kCharsPerKey << (__type))


typedef struct Key {
    KeyType         type;
    USBKeyCode      keyCode;
    SourceLocation  loc;        // Location of the key statement in the .keys file
    uint32_t        ch[kCharsPerKey];
} Key;

typedef struct KeysTable {
    Key*    table;
    size_t  count;
    size_t  capacity;
} KeysTable;



typedef KeyType RangeType;

typedef struct KeyRange {
    RangeType   keyType;        // kKeyType_XXX
    size_t      lowerKeyIndex;  // Index into KeysTable
    size_t      upperKeyIndex;  // Index into KeysTable
} KeyRange;

typedef struct RangesTable {
    KeyRange*   table;
    size_t      count;
    size_t      capacity;
} RangesTable;


typedef struct KeyMap {
    KeysTable   keys;
    RangesTable ranges;
} KeyMap;


// Compiler output file format
enum OutputFormat {
    kOutputFormat_Binary,       // .keymap file
    kOutputFormat_C             // C source code
};


////////////////////////////////////////////////////////////////////////////////
// Errors
////////////////////////////////////////////////////////////////////////////////

static const char* gArgv_Zero = "";

// Path and stream of the output file while it is being written. vfatal()
// deletes a partially written output file.
static const char* gOutPath = NULL;
static FILE* gOutFile = NULL;

static void discardPartialOutput(void)
{
    if (gOutPath) {
        if (gOutFile) {
            fclose(gOutFile);
            gOutFile = NULL;
        }
        remove(gOutPath);
        gOutPath = NULL;
    }
}

static void vfatal(const char* fmt, va_list ap)
{
    clap_verror(gArgv_Zero, fmt, ap);
    discardPartialOutput();
    exit(EXIT_FAILURE);
    // NOT REACHED
}

static void fatal(const char* fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vfatal(fmt, ap);
    va_end(ap);
}

static void parse_error(SourceLocation loc, const char* msg)
{
    fatal("line %d:%d: %s", loc.line, loc.column, msg);
    // NOT REACHED
}


////////////////////////////////////////////////////////////////////////////////
// Utilities
////////////////////////////////////////////////////////////////////////////////

static void* xrealloc(void* p, size_t size)
{
    void* np = realloc(p, (size > 0) ? size : 1);

    if (np == NULL) {
        fatal("Out of memory");
        // NOT REACHED
    }
    return np;
}

static FILE* km_open(const char* filename, const char* mode)
{
    FILE* s = fopen(filename, mode);

    if (s == NULL) {
        fatal("Unable to open '%s': %s", filename, strerror(errno));
        // NOT REACHED
    }
    return s;
}

// Opens the output file 'path' and registers it for deletion by fatal()
static FILE* km_open_output(const char* path, const char* mode)
{
    FILE* s = km_open(path, mode);

    gOutPath = path;
    gOutFile = s;
    return s;
}

// Closes the output file and fails if an error occurred while writing it
static void km_close_output(FILE* s)
{
    const bool hasError = (ferror(s) != 0);

    gOutFile = NULL;
    if (fclose(s) != 0 || hasError) {
        fatal("%s: write error: %s", gOutPath, strerror(errno));
        // NOT REACHED
    }
    gOutPath = NULL;
}

static char* createPathWithReplacedExtension(const char* path, const char* newExtension)
{
    const size_t oldPathOverallLength = strlen(path);
    const char* oldPathExtension = strrchr(path, '.');
    const size_t oldExtensionLength = (oldPathExtension) ? strlen(oldPathExtension + 1) : 0;
    const size_t newExtensionLength = (newExtension) ? strlen(newExtension) : 0;
    const size_t oldPathLengthWithDotSansExtension = oldPathOverallLength - oldExtensionLength;
    char* newPath = xrealloc(NULL, oldPathLengthWithDotSansExtension + newExtensionLength + 1);

    memcpy(newPath, path, oldPathLengthWithDotSansExtension);
    newPath[oldPathLengthWithDotSansExtension] = '\0';
    if (newExtension) {
        strcat(newPath, newExtension);
    }
    return newPath;
}

static char* createFilenameFromPath(const char* path)
{
    const char* pathFilename = strrchr(path, '/');
    if (pathFilename == NULL) pathFilename = strrchr(path, '\\');
    pathFilename = (pathFilename) ? pathFilename + 1 : path;
    const char* pathExtension = strrchr(pathFilename, '.');
    const size_t filenameLength = (pathExtension) ? pathExtension - pathFilename : strlen(pathFilename);
    char* filename = xrealloc(NULL, filenameLength + 1);

    memcpy(filename, pathFilename, filenameLength);
    filename[filenameLength] = '\0';

    return filename;
}


////////////////////////////////////////////////////////////////////////////////
// Lexer
////////////////////////////////////////////////////////////////////////////////

// Token types
typedef enum TokenType {
    kTokenType_Eof = 0,
    kTokenType_Key,
    kTokenType_OpeningPara,
    kTokenType_ClosingPara,
    kTokenType_Comma,
    kTokenType_NumberLiteral,        // number
    kTokenType_CharacterLiteral,     // character
    kTokenType_Other                 // character
} TokenType;

typedef struct Token {
    TokenType       type;
    SourceLocation  loc;
    union {
        long        number;
        int         character;
        Identifier  string;
    }           u;
} Token;


static SourceLocation gCurrentLoc;
static int gPreviousLineLastColumn;

static int km_getc(FILE *s)
{
    const int r = getc(s);
    gCurrentLoc.column++;

    if (r == '\n') {
        gPreviousLineLastColumn = gCurrentLoc.column;
        gCurrentLoc.column = 1;
        gCurrentLoc.line++;
    }
    else if (r == EOF) {
        gCurrentLoc.column--;
    }

    return r;
}

static int km_ungetc(int ch, FILE *s)
{
    if (ch == '\n') {
        gCurrentLoc.line--;
        gCurrentLoc.column = gPreviousLineLastColumn;
    }
    else if (ch != EOF) {
        gCurrentLoc.column--;
    }
    return ungetc(ch, s);
}

static void skipLineComment(FILE *s)
{
    while (true) {
        const int ch = km_getc(s);

        if (ch == '\n' || ch == EOF) {
            km_ungetc(ch, s);
            break;
        }
    }
}

static void readIdentifier(FILE *s, int firstChar, Identifier id)
{
    int i = 0;

    id[i++] = (char) firstChar;
    while (i < kMaxIdentifierLength - 1) {
        const int ch = km_getc(s);

        if (ch == EOF || !isalpha(ch)) {
            km_ungetc(ch, s);
            break;
        }
        id[i++] = (char) ch;
    }
    id[i] = '\0';
}

// Reads a decimal, octal (leading 0) or hexadecimal (leading 0x) number with an
// optional leading '+' or '-' sign. 'firstChar' is the first character of the
// number literal.
static long readNumberLiteral(FILE *s, int firstChar, SourceLocation loc)
{
    char digits[24];
    size_t i = 0;
    bool isNegative = false;
    int radix = 10;
    int ch = firstChar;

    if (ch == '+' || ch == '-') {
        isNegative = (ch == '-');
        ch = km_getc(s);
        if (ch == EOF || !isdigit(ch)) {
            parse_error(loc, "expected a digit after the sign");
            // NOT REACHED
        }
    }

    if (ch == '0') {
        const int ch2 = km_getc(s);

        if (ch2 == 'x' || ch2 == 'X') {
            radix = 16;
            ch = km_getc(s);
        }
        else {
            radix = 8;
            km_ungetc(ch2, s);
        }
    }

    // Collect all alphanumeric characters so that a malformed literal like
    // '08' or '12ab' is reported as an error instead of being split into
    // multiple tokens
    while (ch != EOF && isalnum(ch)) {
        if (i == sizeof(digits) - 1) {
            parse_error(loc, "number literal is too long");
            // NOT REACHED
        }
        digits[i++] = (char) ch;
        ch = km_getc(s);
    }
    km_ungetc(ch, s);
    digits[i] = '\0';

    if (i == 0) {
        if (radix == 8) {
            // Just a '0'
            return 0;
        }
        parse_error(loc, "expected hexadecimal digits after '0x'");
        // NOT REACHED
    }

    char* ep;
    errno = 0;
    const long val = strtol(digits, &ep, radix);
    if (*ep != '\0') {
        parse_error(loc, "invalid number literal");
        // NOT REACHED
    }
    if (errno == ERANGE) {
        parse_error(loc, "number literal is out of range");
        // NOT REACHED
    }

    return (isNegative) ? -val : val;
}

static int hexDigitValue(int ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static int readEscapedCharacter(FILE *s)
{
    const int ch = km_getc(s);

    switch (ch) {
        case 'n':   return 0x0a;
        case 'r':   return 0x0d;
        case 'b':   return 0x08;
        case 't':   return 0x09;
        case 'e':   return 0x1b;
        case '\'':  return '\'';
        case '\"':  return '\"';
        case '\\':  return '\\';

        case 'x': {
            // Exactly two hexadecimal digits
            const int d1 = hexDigitValue(km_getc(s));
            const int d0 = hexDigitValue(km_getc(s));

            if (d1 < 0 || d0 < 0) {
                parse_error(gCurrentLoc, "expected two hexadecimal digits after \\x");
                // NOT REACHED
            }
            return (d1 << 4) | d0;
        }

        default:    parse_error(gCurrentLoc, "expected a valid escaped character"); return 0;
    }
}

static int readCharacterLiteral(FILE *s)
{
    int ch = km_getc(s);

    if (ch == '\\') {
        ch = readEscapedCharacter(s);
    }
    else if (ch > 0x7f) {
        parse_error(gCurrentLoc, "expected an ASCII character. Use a number instead");
        // NOT REACHED
    }
    if (km_getc(s) != '\'') {
        parse_error(gCurrentLoc, "expected a ' character");
    }

    return ch;
}

static Token getNextToken(FILE *s)
{
    Token t;

    while (true) {
        const int ch = km_getc(s);

        switch (ch) {
            case EOF:
                t.type = kTokenType_Eof;
                t.loc = gCurrentLoc;
                return t;

            case '(':
                t.type = kTokenType_OpeningPara;
                t.loc = gCurrentLoc;
                return t;

            case ')':
                t.type = kTokenType_ClosingPara;
                t.loc = gCurrentLoc;
                return t;

            case ',':
                t.type = kTokenType_Comma;
                t.loc = gCurrentLoc;
                return t;

            case '\'':
                t.type = kTokenType_CharacterLiteral;
                t.loc = gCurrentLoc;
                t.u.character = readCharacterLiteral(s);
                return t;

            case '/': {
                const int ch2 = km_getc(s);

                if (ch2 == '/') {
                    skipLineComment(s);
                } else {
                    km_ungetc(ch2, s);
                    t.type = kTokenType_Other;
                    t.loc = gCurrentLoc;
                    t.u.character = ch;
                    return t;
                }
                break;
            }

            case '+':
            case '-':
                t.type = kTokenType_NumberLiteral;
                t.loc = gCurrentLoc;
                t.u.number = readNumberLiteral(s, ch, t.loc);
                return t;

            default:
                if (!isspace(ch)) {
                    t.loc = gCurrentLoc;
                    if (isdigit(ch)) {
                        t.type = kTokenType_NumberLiteral;
                        t.u.number = readNumberLiteral(s, ch, t.loc);
                    } else {
                        readIdentifier(s, ch, t.u.string);
                        if (!strcmp(t.u.string, "key")) {
                            t.type = kTokenType_Key;
                        } else {
                            t.type = kTokenType_Other;
                            t.u.character = ch;
                        }
                    }
                    return t;
                }
                break;
        }
    }
}

////////////////////////////////////////////////////////////////////////////////
// Parser
////////////////////////////////////////////////////////////////////////////////

#define expectToken(ttype, err_msg) \
    t = getNextToken(s); \
    if (t.type != ttype) { parse_error(t.loc, err_msg); }

#define expectComma() \
    expectToken(kTokenType_Comma, "expected a comma")

static uint32_t parseCharacter(FILE *s)
{
    Token t = getNextToken(s);

    if (t.type == kTokenType_NumberLiteral) {
        if (t.u.number < 0 || t.u.number > 0x10ffff) {
            parse_error(t.loc, "character value is out of range (0..0x10ffff)");
            // NOT REACHED
        }
        if (t.u.number >= 0xd800 && t.u.number <= 0xdfff) {
            parse_error(t.loc, "a surrogate is not a valid character");
            // NOT REACHED
        }
        return (uint32_t) t.u.number;
    }
    else if (t.type == kTokenType_CharacterLiteral) {
        return (uint32_t) t.u.character;
    }
    else {
        parse_error(t.loc, "expected a character literal or a number");
        // NOT REACHED
        return 0;
    }
}

// Returns the smallest type that is able to hold all characters of the key
static KeyType getKeyType(const Key* pKey)
{
    KeyType type = kKeyType_Ascii;

    for (int i = 0; i < kCharsPerKey; i++) {
        if (pKey->ch[i] > 0xffff) {
            return kKeyType_Utf32;
        }
        else if (pKey->ch[i] > 0x7f) {
            type = kKeyType_Utf16;
        }
    }

    return type;
}

// key(0x0004, 'a', 'A', 0, 0)
// key(0x003a, 0xf704, 0, 0, 0)
static void parseKeyStatement(FILE* s, KeyMap* kmap)
{
    Token t;

    if (kmap->keys.count == kmap->keys.capacity) {
        const size_t newCapacity = kmap->keys.capacity + 32;

        kmap->keys.table = (Key*) xrealloc(kmap->keys.table, newCapacity * sizeof(Key));
        kmap->keys.capacity = newCapacity;
    }

    Key* pKey = &kmap->keys.table[kmap->keys.count];

    pKey->loc = gCurrentLoc;

    expectToken(kTokenType_OpeningPara, "expected a ( character");
    expectToken(kTokenType_NumberLiteral, "expected a USB key scan code");
    if (t.u.number < 0 || t.u.number > 0xffff) {
        parse_error(t.loc, "USB key scan code is out of range (0..0xffff)");
        // NOT REACHED
    }
    pKey->keyCode = (USBKeyCode) t.u.number;

    expectComma();

    // unmodified, shift, alt, shift+alt
    for (int i = 0; i < kCharsPerKey; i++) {
        if (i > 0) {
            expectComma();
        }
        pKey->ch[i] = parseCharacter(s);
    }
    pKey->type = getKeyType(pKey);

    expectToken(kTokenType_ClosingPara, "expected a ) character");
    kmap->keys.count++;
}

static void parseKeysFile(FILE* s, KeyMap* kmap)
{
    bool done = false;

    memset(kmap, 0, sizeof(KeyMap));
    gCurrentLoc.line = 1;
    gCurrentLoc.column = 1;

    while (!done) {
        const Token t = getNextToken(s);

        switch (t.type) {
            case kTokenType_Key:
                parseKeyStatement(s, kmap);
                break;

            case kTokenType_Eof:
                done = true;
                break;

            default:
                parse_error(t.loc, "expected a 'key' statement");
                break;
        }
    }
}

static void freeKeyMap(KeyMap* kmap)
{
    if (kmap) {
        free(kmap->keys.table);
        free(kmap->ranges.table);
        memset(kmap, 0, sizeof(KeyMap));
    }
}


////////////////////////////////////////////////////////////////////////////////
// Ranges finder
////////////////////////////////////////////////////////////////////////////////

static int keyCodeSorter(const void* lhs, const void* rhs)
{
    return ((int) ((const Key*)lhs)->keyCode) - ((int) ((const Key*)rhs)->keyCode);
}

static void calculateKeyRanges(KeyMap* kmap)
{
    Key* pKeys = kmap->keys.table;
    const size_t nKeys = kmap->keys.count;

    qsort(pKeys, nKeys, sizeof(Key), keyCodeSorter);

    // A key code may only be mapped once. A duplicate would break the
    // assumption that a range holds exactly one key per key code
    for (size_t i = 1; i < nKeys; i++) {
        if (pKeys[i].keyCode == pKeys[i - 1].keyCode) {
            const Key* pLater = (pKeys[i].loc.line > pKeys[i - 1].loc.line) ? &pKeys[i] : &pKeys[i - 1];

            parse_error(pLater->loc, "duplicate USB key scan code");
            // NOT REACHED
        }
    }

    for (size_t i = 0; i < nKeys; i++) {
        bool isEndOfRange = false;

        if (i == 0
            || (pKeys[i].keyCode - pKeys[i - 1].keyCode) > 1
            || pKeys[i].type != pKeys[i - 1].type) {
            isEndOfRange = true;
        }

        if (isEndOfRange) {
            // Update the upper bound of the previous range
            if (kmap->ranges.count > 0) {
                kmap->ranges.table[kmap->ranges.count - 1].upperKeyIndex = i - 1;
            }

            if (kmap->ranges.count == kmap->ranges.capacity) {
                const size_t newCapacity = kmap->ranges.capacity + 8;

                kmap->ranges.table = (KeyRange*) xrealloc(kmap->ranges.table, newCapacity * sizeof(KeyRange));
                kmap->ranges.capacity = newCapacity;
            }

            kmap->ranges.table[kmap->ranges.count].keyType = pKeys[i].type;
            kmap->ranges.table[kmap->ranges.count].lowerKeyIndex = i;
            kmap->ranges.table[kmap->ranges.count].upperKeyIndex = i;
            kmap->ranges.count++;
        }
    }

    // Update the upper bound of the last range
    if (kmap->ranges.count > 0) {
        kmap->ranges.table[kmap->ranges.count - 1].upperKeyIndex = kmap->keys.count - 1;
    }
}


////////////////////////////////////////////////////////////////////////////////
// Compile keymaps
////////////////////////////////////////////////////////////////////////////////

typedef enum Endianness {
    Endian_Big = 0,
    Endian_Little
} Endianness;

typedef struct Data {
    uint8_t*    bytes;
    size_t      count;
    size_t      capacity;
} Data;

typedef struct PatchLocation {
    size_t      offsetToPatchLocation;
    const void* label;
} PatchLocation;

typedef struct PatchLocations {
    PatchLocation*  table;
    size_t          count;
    size_t          capacity;
} PatchLocations;

typedef struct CompiledKeyMap {
    Data            data;
    PatchLocations  patchLocs;
} CompiledKeyMap;


static uint16_t getLocationCounter(const CompiledKeyMap* ckmap)
{
    return (uint16_t) ckmap->data.count;
}

static void addPatchLocation(CompiledKeyMap* ckmap, size_t offsetToPatchLocation, const void* label)
{
    if (ckmap->patchLocs.count == ckmap->patchLocs.capacity) {
        const size_t newCapacity = ckmap->patchLocs.capacity + 16;

        ckmap->patchLocs.table = (PatchLocation*) xrealloc(ckmap->patchLocs.table, newCapacity * sizeof(PatchLocation));
        ckmap->patchLocs.capacity = newCapacity;
    }

    ckmap->patchLocs.table[ckmap->patchLocs.count].offsetToPatchLocation = offsetToPatchLocation;
    ckmap->patchLocs.table[ckmap->patchLocs.count].label = label;
    ckmap->patchLocs.count++;
}

static void patch16(CompiledKeyMap *ckmap, size_t offsetToPatchLocation, uint16_t w)
{
    uint8_t* p = &ckmap->data.bytes[offsetToPatchLocation];
    p[0] = (w >> 8) & 0xff;
    p[1] = (w >> 0) & 0xff;
}

static void patchLabeled16(CompiledKeyMap* ckmap, const void* label, uint16_t w)
{
    for (size_t i = 0; i < ckmap->patchLocs.count; i++) {
        const PatchLocation* pCurPatch = &ckmap->patchLocs.table[i];

        if (pCurPatch->label == label) {
            patch16(ckmap, pCurPatch->offsetToPatchLocation, w);
        }
    }
}

// Makes room for 'nBytes' more bytes. Fails if the key map would grow past the
// largest size that the 16 bit offsets and size field can describe.
static void ensureCompiledKeyMapSize(CompiledKeyMap* ckmap, size_t nBytes)
{
    const size_t minCapacity = ckmap->data.count + nBytes;

    if (minCapacity > kKeyMap_MaxSize) {
        fatal("Compiled key map is too big");
        // NOT REACHED
    }

    if (minCapacity > ckmap->data.capacity) {
        size_t newCapacity = (ckmap->data.capacity > 0) ? ckmap->data.capacity * 2 : 4096;

        if (newCapacity < minCapacity) {
            newCapacity = minCapacity;
        }

        ckmap->data.bytes = (uint8_t*) xrealloc(ckmap->data.bytes, newCapacity);
        ckmap->data.capacity = newCapacity;
    }
}

// Returns the offset to the 16bit value that was just written out
static size_t write16(CompiledKeyMap* ckmap, uint16_t w)
{
    ensureCompiledKeyMapSize(ckmap, 2);
    patch16(ckmap, ckmap->data.count, w);
    ckmap->data.count += 2;
    return ckmap->data.count - 2;
}

static void write8(CompiledKeyMap* ckmap, uint8_t b)
{
    ensureCompiledKeyMapSize(ckmap, 1);
    ckmap->data.bytes[ckmap->data.count++] = b;
}

static void write32(CompiledKeyMap* ckmap, uint32_t l)
{
    write16(ckmap, (uint16_t) (l >> 16));
    write16(ckmap, (uint16_t) (l & 0xffff));
}

static void compileKeyMap_Type0(KeyMap* kmap, CompiledKeyMap* ckmap)
{
    // Write the key map
    write16(ckmap, kKeyMapType_0);
    const size_t keyMapSizeOffset = write16(ckmap, 0);  // overall map size
    write16(ckmap, kmap->ranges.count);

    if (kmap->ranges.count > 0) {
        // Write the key range offset slots in the key map header
        const size_t offsetToFirstRangeOffset = getLocationCounter(ckmap);

        for (size_t i = 0; i < kmap->ranges.count; i++) {
            write16(ckmap, 0);
        }


        // Write key ranges
        for (size_t i = 0; i < kmap->ranges.count; i++) {
            const KeyRange* pCurRange = &kmap->ranges.table[i];

            const size_t offsetToCurRange = write16(ckmap, pCurRange->keyType);
            write16(ckmap, kmap->keys.table[pCurRange->lowerKeyIndex].keyCode);
            write16(ckmap, kmap->keys.table[pCurRange->upperKeyIndex].keyCode);
            addPatchLocation(ckmap, write16(ckmap, 0), pCurRange);

            // Back-patch the range offset in the key map header range table
            patch16(ckmap, offsetToFirstRangeOffset + 2 * i, offsetToCurRange);
        }


        // Write one key trap table per range
        for (size_t r = 0; r < kmap->ranges.count; r++) {
            const KeyRange* pCurRange = &kmap->ranges.table[r];

            // Back-patch the offset to the start of the key trap table in the key range record
            patchLabeled16(ckmap, pCurRange, getLocationCounter(ckmap));


            // Write the key traps for the current range
            for (size_t k = pCurRange->lowerKeyIndex; k <= pCurRange->upperKeyIndex; k++) {
                const Key* pCurKey = &kmap->keys.table[k];

                for (int i = 0; i < kCharsPerKey; i++) {
                    switch (pCurKey->type) {
                        case kKeyType_Ascii:
                            write8(ckmap, (uint8_t) pCurKey->ch[i]);
                            break;

                        case kKeyType_Utf16:
                            write16(ckmap, (uint16_t) pCurKey->ch[i]);
                            break;

                        case kKeyType_Utf32:
                            write32(ckmap, pCurKey->ch[i]);
                            break;

                        default:
                            abort();
                            break;
                    }
                }
            }
        }
    }


    // Patch the key map size in
    patch16(ckmap, keyMapSizeOffset, ckmap->data.count);
}

static void freeCompiledKeyMap(CompiledKeyMap* ckmap)
{
    if (ckmap) {
        free(ckmap->patchLocs.table);
        free(ckmap->data.bytes);
        memset(ckmap, 0, sizeof(CompiledKeyMap));
    }
}

static void writeKeyMap_Binary(CompiledKeyMap* ckmap, const char *pathToKeysFile)
{
    char* pathToKeymapsFile = createPathWithReplacedExtension(pathToKeysFile, "keymap");
    FILE* s = km_open_output(pathToKeymapsFile, "wb");

    (void) fwrite(ckmap->data.bytes, 1, ckmap->data.count, s);
    km_close_output(s);
    free(pathToKeymapsFile);
}

// Replaces every character in 'name' that isn't valid in a C identifier with '_'
static void makeCIdentifier(char* name)
{
    for (char* p = name; *p != '\0'; p++) {
        if (!isalnum((unsigned char)*p) && *p != '_') {
            *p = '_';
        }
    }
}

static void writeKeyMap_C_Source(CompiledKeyMap* ckmap, const char *pathToKeysFile)
{
    char* pathToKeymapsFile = createPathWithReplacedExtension(pathToKeysFile, "c");
    char* filename = createFilenameFromPath(pathToKeymapsFile);
    // Binary mode because we want LF line endings on every host
    FILE* s = km_open_output(pathToKeymapsFile, "wb");
    const size_t nBytesToWrite = ckmap->data.count;
    const size_t nBytesPerRow = 16;
    size_t nBytesWritten = 0;

    makeCIdentifier(filename);

    fputs("// SPDX-License-Identifier: MIT\n", s);
    fputs("//\n", s);
    fputs("// Copyright (c) 2026 Dietmar Planitzer\n", s);
    fputs("//\n\n", s);
    fputs("// Auto-generated by the keymap tool.\n", s);
    fputs("// Do not edit.\n\n", s);

    fprintf(s, "const unsigned char gKeyMap_%s[%u] = {\n", filename, (unsigned) ckmap->data.count);
    while (nBytesWritten < nBytesToWrite) {
        const size_t nColumns = (nBytesWritten + nBytesPerRow > nBytesToWrite) ? nBytesToWrite - nBytesWritten : nBytesPerRow;

        fputs("   ", s);
        for (size_t i = 0; i < nColumns; i++) {
            fprintf(s, "0x%02x", (unsigned) ckmap->data.bytes[nBytesWritten + i]);
            if (i < (nColumns - 1)) {
                fputs(", ", s);
            }
        }
        fputs(",\n", s);
        nBytesWritten += nColumns;
    }
    fputs("};\n\n", s);

    km_close_output(s);
    free(filename);
    free(pathToKeymapsFile);
}

static void compileKeyMap(const char *pathToKeysFile, enum OutputFormat format)
{
    FILE* inFile = km_open(pathToKeysFile, "r");

    KeyMap kmap = {0};
    CompiledKeyMap ckmap = {0};

    parseKeysFile(inFile, &kmap);
    fclose(inFile);
    calculateKeyRanges(&kmap);

    compileKeyMap_Type0(&kmap, &ckmap);
    switch (format) {
        case kOutputFormat_Binary:
            writeKeyMap_Binary(&ckmap, pathToKeysFile);
            break;

        case kOutputFormat_C:
            writeKeyMap_C_Source(&ckmap, pathToKeysFile);
            break;

        default:
            abort();
            break;
    }

    freeCompiledKeyMap(&ckmap);
    freeKeyMap(&kmap);
}


////////////////////////////////////////////////////////////////////////////////
// Decompile a keymap file
////////////////////////////////////////////////////////////////////////////////

// Size of the key map header: type, size and range count
#define kKeyMap_HeaderSize  6

static void readKeyMapFile(FILE* s, const char* path, Data* data)
{
    uint8_t hdr8[4];

    if (fread(hdr8, 1, 4, s) != 4) {
        fatal("%s: not a compiled key map file (expected a .keymap file)", path);
        // NOT REACHED
    }

    const uint16_t type = (uint16_t)((((uint8_t)hdr8[0]) << 8) | ((uint8_t)hdr8[1]));
    const uint16_t size = (uint16_t)((((uint8_t)hdr8[2]) << 8) | ((uint8_t)hdr8[3]));

    // Type 0 is the only key map type and its header starts with the bytes
    // 00 00. Anything else is most likely not a compiled key map at all, e.g.
    // a .keys text file
    if (type != kKeyMapType_0) {
        fatal("%s: not a compiled key map file (expected a .keymap file)", path);
        // NOT REACHED
    }
    if (size < kKeyMap_HeaderSize) {
        fatal("%s: corrupt key map: size %u is too small", path, (unsigned) size);
        // NOT REACHED
    }

    data->bytes = (uint8_t*) xrealloc(NULL, size);
    data->count = size;
    data->capacity = size;

    rewind(s);
    if (fread(data->bytes, 1, size, s) != size) {
        fatal("%s: corrupt key map: file is shorter than its size field (%u bytes)", path, (unsigned) size);
        // NOT REACHED
    }
}

static uint8_t read8(const Data* data, uint16_t* offset)
{
    if ((size_t)*offset + 1 > data->count) {
        fatal("Out-of-range offset: %u (%u)", (unsigned) *offset, (unsigned) data->count);
        // NOT REACHED
    }
    return data->bytes[(*offset)++];
}

static uint16_t read16(const Data* data, uint16_t* offset)
{
    if ((size_t)*offset + 2 > data->count) {
        fatal("Out-of-range offset: %u (%u)", (unsigned) *offset, (unsigned) data->count);
        // NOT REACHED
    }

    const uint8_t hb = data->bytes[(*offset)++];
    const uint8_t lb = data->bytes[(*offset)++];

    return (uint16_t)((hb << 8) | lb);
}

static uint32_t read32(const Data* data, uint16_t* offset)
{
    const uint32_t hw = read16(data, offset);
    const uint32_t lw = read16(data, offset);

    return (hw << 16) | lw;
}

// Writes the character 'ch' of a key. A 0 is written as a plain 0 to make it stand
// out. Non-printable and non-ASCII characters without a named escape are written as
// a hex number.
static void writeFormattedCharacter(uint32_t ch, FILE* s)
{
    switch (ch) {
        case 0:     fputc('0', s); break;
        case '\\':  fputs("'\\\\'", s); break;
        case '\'':  fputs("'\\''", s); break;
        case '\n':  fputs("'\\n'", s); break;
        case '\r':  fputs("'\\r'", s); break;
        case '\t':  fputs("'\\t'", s); break;
        case '\b':  fputs("'\\b'", s); break;
        case 0x1b:  fputs("'\\e'", s); break;

        default:
            if (ch >= 0x20 && ch < 0x7f) {
                fprintf(s, "'%c'", (int) ch);
            }
            else {
                fprintf(s, (ch > 0xff) ? "0x%04x" : "0x%02x", (unsigned) ch);
            }
            break;
    }
}

static void decompileKeyTrap(KeyType type, uint16_t keyTrapOffset, uint16_t usbKeyCode, const Data* data, FILE* out)
{
    uint16_t offset = keyTrapOffset;

    fprintf(out, "key(0x%04x", (unsigned) usbKeyCode);
    for (int i = 0; i < kCharsPerKey; i++) {
        uint32_t ch;

        switch (type) {
            case kKeyType_Ascii:    ch = read8(data, &offset); break;
            case kKeyType_Utf16:    ch = read16(data, &offset); break;
            default:                ch = read32(data, &offset); break;
        }

        fputs(", ", out);
        writeFormattedCharacter(ch, out);
    }
    fputs(")\n", out);
}

static void decompileKeyRange(uint16_t keyRangeOffset, const Data* data, FILE* out)
{
    uint16_t offset = keyRangeOffset;
    const uint16_t type = read16(data, &offset);
    const uint16_t lowerUsbKeyCode = read16(data, &offset);
    const uint16_t upperUsbKeyCode = read16(data, &offset);
    const uint16_t keyTrapsOffset = read16(data, &offset);

    if (upperUsbKeyCode < lowerUsbKeyCode) {
        fatal("Corrupt key map: invalid key range 0x%04x..0x%04x", (unsigned) lowerUsbKeyCode, (unsigned) upperUsbKeyCode);
        // NOT REACHED
    }
    const unsigned nKeyTraps = (unsigned) upperUsbKeyCode - lowerUsbKeyCode + 1;

    if (type > kKeyType_Utf32) {
        fatal("Unknown key trap type: 0x%x", (unsigned) type);
        // NOT REACHED
    }

    for (unsigned i = 0; i < nKeyTraps; i++) {
        decompileKeyTrap((KeyType) type, (uint16_t) (keyTrapsOffset + i * sizeofKeyTrap(type)), (uint16_t) (lowerUsbKeyCode + i), data, out);
    }
}

static void decompileKeyMap(const char* pathToKeymapsFile)
{
    FILE* in = km_open(pathToKeymapsFile, "rb");
    FILE* out = stdout;
    Data data;

    readKeyMapFile(in, pathToKeymapsFile, &data);

    fclose(in);

    uint16_t offset = 0;
    fprintf(out, "// Key map type: 0x%04x\n", (unsigned) read16(&data, &offset));
    fprintf(out, "// Key map size: %u\n", (unsigned) read16(&data, &offset));
    const uint16_t nRanges = read16(&data, &offset);
    fprintf(out, "// Key map ranges: %u\n", (unsigned) nRanges);
    fputc('\n', out);

    for (uint16_t i = 0; i < nRanges; i++) {
        decompileKeyRange(read16(&data, &offset), &data, out);
    }

    free(data.bytes);
}


////////////////////////////////////////////////////////////////////////////////
// main
////////////////////////////////////////////////////////////////////////////////

static const char* format_enum[] = {"binary", "C", NULL};

static const char* path = "";
static const char* cmd_id = "";
static int format_id = kOutputFormat_Binary;

CLAP_DECL(params,
    CLAP_VERSION("1.0"),
    CLAP_HELP(),
    CLAP_USAGE("keymap <command> ..."),

    CLAP_REQUIRED_COMMAND("compile", &cmd_id, "<path>", "Compiles a .keys file to a like-named .keymap file."),
        CLAP_ENUM('f', "format", &format_id, format_enum, "Selects the output format ('binary', 'C')."),
        CLAP_REQUIRED_POSITIONAL_STRING(&path, "expected a .keys file"),
    CLAP_REQUIRED_COMMAND("decompile", &cmd_id, "<path>", "Decompiles a .keymap file and lists its contents."),
        CLAP_REQUIRED_POSITIONAL_STRING(&path, "expected a .keymaps file")
);


int main(int argc, char* argv[])
{
    gArgv_Zero = argv[0];
    clap_parse(0, params, argc, (const char**)argv);

    if (!strcmp(cmd_id, "compile")) {
        compileKeyMap(path, format_id);
        puts("OK");
    }
    else if (!strcmp(cmd_id, "decompile")) {
        decompileKeyMap(path);
    }

    return EXIT_SUCCESS;
}
