/* Mastercode: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/mastercode.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_MASTERCODE_NAME "Mastercode"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_mastercode;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_mastercode (sgtab_protocols[SGTAB_MASTERCODE])
#endif
