/* QNX has no <endian.h>. BB10 phones are little-endian ARM.
 * After tools/build-espeak-qnx.sh of Megler (GPL-3.0),
 * https://github.com/Computershik73/megler-bb10 */
#ifndef OBM_ESPEAK_ENDIAN_H
#define OBM_ESPEAK_ENDIAN_H
#ifndef __QNX__
#include_next <endian.h>
#else
#include <stdint.h>
#ifndef LITTLE_ENDIAN
#define LITTLE_ENDIAN 1234
#endif
#ifndef BIG_ENDIAN
#define BIG_ENDIAN 4321
#endif
#ifndef BYTE_ORDER
#define BYTE_ORDER LITTLE_ENDIAN
#endif
#ifndef le16toh
#define le16toh(x) ((uint16_t)(x))
#define le32toh(x) ((uint32_t)(x))
#define le64toh(x) ((uint64_t)(x))
#define htole16(x) ((uint16_t)(x))
#define htole32(x) ((uint32_t)(x))
#define htole64(x) ((uint64_t)(x))
#endif
#endif
#endif
