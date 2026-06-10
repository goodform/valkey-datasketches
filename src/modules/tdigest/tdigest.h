#ifndef VALKEY_DATASKETCHES_TDIGEST_H_
#define VALKEY_DATASKETCHES_TDIGEST_H_

#include "valkeymodule.h"

int TdigestType_Register(ValkeyModuleCtx *ctx);
int TdigestCommands_Register(ValkeyModuleCtx *ctx);

#endif  // VALKEY_DATASKETCHES_TDIGEST_H_
