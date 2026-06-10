#ifndef VALKEY_DATASKETCHES_VAROPT_H_
#define VALKEY_DATASKETCHES_VAROPT_H_

#include "valkeymodule.h"

int VaroptType_Register(ValkeyModuleCtx *ctx);
int VaroptCommands_Register(ValkeyModuleCtx *ctx);

#endif  // VALKEY_DATASKETCHES_VAROPT_H_
