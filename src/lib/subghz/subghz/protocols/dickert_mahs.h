/* dickert_mahs: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/dickert_mahs.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_DICKERT_MAHS_NAME "Dickert_MAHS"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_dickert_mahs;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_dickert_mahs (sgtab_protocols[SGTAB_DICKERT_MAHS])
#endif
