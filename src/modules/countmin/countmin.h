#ifndef VALKEY_DATASKETCHES_COUNTMIN_H_
#define VALKEY_DATASKETCHES_COUNTMIN_H_

#include "valkeymodule.h"

int CountminType_Register(ValkeyModuleCtx *ctx);
int CountminCommands_Register(ValkeyModuleCtx *ctx);

#endif  // VALKEY_DATASKETCHES_COUNTMIN_H_
