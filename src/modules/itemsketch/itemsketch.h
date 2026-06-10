#ifndef VALKEY_DATASKETCHES_ITEMSKETCH_H_
#define VALKEY_DATASKETCHES_ITEMSKETCH_H_

#include "valkeymodule.h"

int ItemsketchType_Register(ValkeyModuleCtx *ctx);
int ItemsketchCommands_Register(ValkeyModuleCtx *ctx);

#endif  // VALKEY_DATASKETCHES_ITEMSKETCH_H_
