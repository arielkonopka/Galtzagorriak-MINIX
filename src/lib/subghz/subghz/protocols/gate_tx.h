/* GateTX: a table protocol (src/lib/subghz/sgtab/protocols.sgt); the C
 * file it was is src/lib/subghz/subghz/reference/gate_tx.c (host tests only). */
#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_GATE_TX_NAME "GateTX"

#ifdef SGTAB_REFERENCE
extern const SubGhzProtocol subghz_protocol_gate_tx;
#else
#include "../../sgtab/sgtab.h"
#define subghz_protocol_gate_tx (sgtab_protocols[SGTAB_GATE_TX])
#endif
