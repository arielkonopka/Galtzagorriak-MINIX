/* Honeywell: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/honeywell_wdb.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_HONEYWELL_WDB_NAME "Honeywell"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_honeywell_wdb;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_honeywell_wdb (sgtab_protocols[SGTAB_HONEYWELL_WDB])
#endif
