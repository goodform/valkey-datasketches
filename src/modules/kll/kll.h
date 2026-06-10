#ifndef VALKEY_DATASKETCHES_KLL_H_
#define VALKEY_DATASKETCHES_KLL_H_

#include "valkeymodule.h"

int KllType_Register(ValkeyModuleCtx *ctx);
int KllCommands_Register(ValkeyModuleCtx *ctx);

#endif  // VALKEY_DATASKETCHES_KLL_H_
