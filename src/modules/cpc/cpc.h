#ifndef VALKEY_DATASKETCHES_CPC_H_
#define VALKEY_DATASKETCHES_CPC_H_

#include "valkeymodule.h"

/**
 * Register the CPC data type with Valkey.
 */
int CpcType_Register(ValkeyModuleCtx *ctx);

/**
 * Register CPC commands (SKETCH.CPC.ADD, SKETCH.CPC.COUNT, SKETCH.CPC.MERGE, SKETCH.CPC.RESTORE).
 */
int CpcCommands_Register(ValkeyModuleCtx *ctx);

#endif  // VALKEY_DATASKETCHES_CPC_H_
