#ifndef VALKEY_DATASKETCHES_REQ_H_
#define VALKEY_DATASKETCHES_REQ_H_

#include "valkeymodule.h"

int ReqType_Register(ValkeyModuleCtx *ctx);
int ReqCommands_Register(ValkeyModuleCtx *ctx);

#endif  // VALKEY_DATASKETCHES_REQ_H_
