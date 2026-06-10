#include "valkeymodule.h"
#include "sketches/algorithms.h"
#include "cpc/cpc.h"
#include "hll/hll.h"
#include "theta/theta.h"
#include "tuple/tuple.h"
#include "kll/kll.h"
#include "req/req.h"
#include "tdigest/tdigest.h"
#include "longsketch/longsketch.h"
#include "itemsketch/itemsketch.h"
#include "reservoir/reservoir.h"
#include "varopt/varopt.h"
#include "countmin/countmin.h"

#define MODULE_VERSION 999999
#define MODULE_NAME "datasketches"

static int Command_SketchInfo(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    VALKEYMODULE_NOT_USED(argv);

    if (argc != 1) {
        return ValkeyModule_WrongArity(ctx);
    }

    const auto &algorithms = datasketches::GetImplementedAlgorithms();

    ValkeyModule_ReplyWithArray(ctx, 6);

    ValkeyModule_ReplyWithSimpleString(ctx, "module_name");
    ValkeyModule_ReplyWithSimpleString(ctx, MODULE_NAME);

    ValkeyModule_ReplyWithSimpleString(ctx, "version");
    ValkeyModule_ReplyWithLongLong(ctx, MODULE_VERSION);

    ValkeyModule_ReplyWithSimpleString(ctx, "algorithms");
    ValkeyModule_ReplyWithArray(ctx, algorithms.size());
    for (const auto &algo : algorithms) {
        ValkeyModule_ReplyWithSimpleString(ctx, algo.c_str());
    }

    return VALKEYMODULE_OK;
}

extern "C" int ValkeyModule_OnLoad(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    VALKEYMODULE_NOT_USED(argv);
    VALKEYMODULE_NOT_USED(argc);

    if (ValkeyModule_Init(ctx, MODULE_NAME, MODULE_VERSION, VALKEYMODULE_APIVER_1)
        == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }

    if (ValkeyModule_CreateCommand(ctx, "sketch.info", Command_SketchInfo,
                                   "readonly", 0, 0, 0) == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }

    if (CpcType_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (CpcCommands_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (HllType_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (HllCommands_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (ThetaType_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (ThetaCommands_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (TupleType_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (TupleCommands_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (KllType_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (KllCommands_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (ReqType_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (ReqCommands_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (TdigestType_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (TdigestCommands_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (LongsketchType_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (LongsketchCommands_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (ItemsketchType_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (ItemsketchCommands_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (ReservoirType_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (ReservoirCommands_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (VaroptType_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (VaroptCommands_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;

    if (CountminType_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;
    if (CountminCommands_Register(ctx) == VALKEYMODULE_ERR) return VALKEYMODULE_ERR;

    return VALKEYMODULE_OK;
}
