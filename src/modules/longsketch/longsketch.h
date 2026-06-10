#ifndef VALKEY_DATASKETCHES_LONGSKETCH_H_
#define VALKEY_DATASKETCHES_LONGSKETCH_H_

#include "valkeymodule.h"

int LongsketchType_Register(ValkeyModuleCtx *ctx);
int LongsketchCommands_Register(ValkeyModuleCtx *ctx);

#endif  // VALKEY_DATASKETCHES_LONGSKETCH_H_
