/* iDo 117/111: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/ido.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_IDO_NAME "iDo 117/111"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_ido;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_ido (sgtab_protocols[SGTAB_IDO])
#endif
