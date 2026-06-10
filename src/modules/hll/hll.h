#ifndef VALKEY_DATASKETCHES_HLL_H_
#define VALKEY_DATASKETCHES_HLL_H_

#include "valkeymodule.h"

int HllType_Register(ValkeyModuleCtx *ctx);
int HllCommands_Register(ValkeyModuleCtx *ctx);

#endif  // VALKEY_DATASKETCHES_HLL_H_
