//
//  ext/endian.h
//  libc, libsc
//
//  Created by Dietmar Planitzer on 3/11/24.
//  Copyright © 2024 Dietmar Planitzer. All rights reserved.
//

#ifndef _EXT_ENDIAN_H
#define _EXT_ENDIAN_H 1

#include <ext/byteswap.h>

__CPP_BEGIN

// __BYTE_ORDER__ is predefined by gcc and clang on every target (e.g. ARM Linux
// with gcc, which doesn't define __LITTLE_ENDIAN__). MSVC defines neither, so
// its targets are listed explicitly.
#if defined(__M68K__) || defined(__BIG_ENDIAN__) \
    || (defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#define __BYTE_ORDER_BIG__ 1
#elif defined(_M_IX86) || defined(_M_X64) || defined(_M_ARM64) || defined(__x86_64__) || defined(__i386__) || defined(__LITTLE_ENDIAN__) \
    || (defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
#define __BYTE_ORDER_LITTLE__ 1
#else
#error "Unknown platform"
#endif


// All conversions return the fixed-width unsigned type, on the byte-swapping and
// on the identity path.
#ifdef __BYTE_ORDER_BIG__

#define htobe16(__w) ((uint16_t)(__w))
#define htobe32(__w) ((uint32_t)(__w))
#define htobe64(__w) ((uint64_t)(__w))

#define be16toh(__w) ((uint16_t)(__w))
#define be32toh(__w) ((uint32_t)(__w))
#define be64toh(__w) ((uint64_t)(__w))


#define htole16(__w) bswap_16(__w)
#define htole32(__w) bswap_32(__w)
#define htole64(__w) bswap_64(__w)

#define le16toh(__w) bswap_16(__w)
#define le32toh(__w) bswap_32(__w)
#define le64toh(__w) bswap_64(__w)

#else

#define htobe16(__w) bswap_16(__w)
#define htobe32(__w) bswap_32(__w)
#define htobe64(__w) bswap_64(__w)

#define be16toh(__w) bswap_16(__w)
#define be32toh(__w) bswap_32(__w)
#define be64toh(__w) bswap_64(__w)


#define htole16(__w) ((uint16_t)(__w))
#define htole32(__w) ((uint32_t)(__w))
#define htole64(__w) ((uint64_t)(__w))

#define le16toh(__w) ((uint16_t)(__w))
#define le32toh(__w) ((uint32_t)(__w))
#define le64toh(__w) ((uint64_t)(__w))

#endif

__CPP_END

#endif /* _EXT_ENDIAN_H */
