/* Doitrand: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/doitrand.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_DOITRAND_NAME "Doitrand"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_doitrand;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_doitrand (sgtab_protocols[SGTAB_DOITRAND])
#endif
