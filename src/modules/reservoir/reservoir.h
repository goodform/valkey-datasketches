#ifndef VALKEY_DATASKETCHES_RESERVOIR_H_
#define VALKEY_DATASKETCHES_RESERVOIR_H_

#include "valkeymodule.h"

/**
 * Register the Reservoir Sampling data type with Valkey.
 */
int ReservoirType_Register(ValkeyModuleCtx *ctx);

/**
 * Register Reservoir Sampling commands.
 */
int ReservoirCommands_Register(ValkeyModuleCtx *ctx);

#endif  // VALKEY_DATASKETCHES_RESERVOIR_H_
