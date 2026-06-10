#ifndef VALKEY_DATASKETCHES_TUPLE_H_
#define VALKEY_DATASKETCHES_TUPLE_H_

#include "valkeymodule.h"

int TupleType_Register(ValkeyModuleCtx *ctx);
int TupleCommands_Register(ValkeyModuleCtx *ctx);

#endif  // VALKEY_DATASKETCHES_TUPLE_H_
