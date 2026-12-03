/* BETT: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/bett.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_BETT_NAME "BETT"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_bett;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_bett (sgtab_protocols[SGTAB_BETT])
#endif
