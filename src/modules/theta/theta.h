#ifndef VALKEY_DATASKETCHES_THETA_H_
#define VALKEY_DATASKETCHES_THETA_H_

#include "valkeymodule.h"

int ThetaType_Register(ValkeyModuleCtx *ctx);
int ThetaCommands_Register(ValkeyModuleCtx *ctx);

#endif  // VALKEY_DATASKETCHES_THETA_H_
