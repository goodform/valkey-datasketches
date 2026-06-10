#include "theta/theta.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <new>
#include <vector>

#include "sketches/theta_a_not_b.h"
#include "sketches/theta_intersection.h"
#include "sketches/theta_sketch.h"
#include "sketches/theta_union.h"

using datasketches::ThetaAnotB;
using datasketches::ThetaIntersection;
using datasketches::ThetaSketch;
using datasketches::ThetaUnion;

struct ThetaObject {
    ThetaSketch sketch;
    ThetaObject() : sketch() {}
    explicit ThetaObject(uint8_t lg_k) : sketch(lg_k) {}
};

static ValkeyModuleType *ThetaType = NULL;

// --------------------------------------------------------------------------
// DataType callbacks
// --------------------------------------------------------------------------

static void ThetaType_Free(void *value) {
    delete static_cast<ThetaObject *>(value);
}

static void ThetaType_RdbSave(ValkeyModuleIO *rdb, void *value) {
    ThetaObject *obj = static_cast<ThetaObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_SaveUnsigned(rdb, 1);
    ValkeyModule_SaveStringBuffer(rdb,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

static void *ThetaType_RdbLoad(ValkeyModuleIO *rdb, int encver) {
    (void)encver;
    uint64_t mod_version = ValkeyModule_LoadUnsigned(rdb);
    if (mod_version != 1) return NULL;

    size_t len;
    char *buf = ValkeyModule_LoadStringBuffer(rdb, &len);
    if (!buf) return NULL;

    ThetaObject *obj = new(std::nothrow) ThetaObject();
    if (!obj) {
        ValkeyModule_Free(buf);
        return NULL;
    }

    try {
        obj->sketch = ThetaSketch::deserialize(
            reinterpret_cast<const uint8_t *>(buf), len);
    } catch (...) {
        delete obj;
        ValkeyModule_Free(buf);
        return NULL;
    }

    ValkeyModule_Free(buf);
    return obj;
}

static void ThetaType_AofRewrite(ValkeyModuleIO *aof, ValkeyModuleString *key,
                                 void *value) {
    ThetaObject *obj = static_cast<ThetaObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_EmitAOF(aof, "SKETCH.THETA.SETRAW", "sb",
                         key,
                         reinterpret_cast<const char *>(bytes.data()),
                         static_cast<size_t>(bytes.size()));
}

static size_t ThetaType_MemUsage(const void *value) {
    const ThetaObject *obj = static_cast<const ThetaObject *>(value);
    return sizeof(ThetaObject) + obj->sketch.get_serialized_size_bytes();
}

// --------------------------------------------------------------------------
// Helper: collect input sketches by numkeys (used by UNION and INTER)
// Returns 0 on success; non-zero with reply already sent on error.
// --------------------------------------------------------------------------

static int collect_theta_inputs(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                int argc, int first_idx, long long numkeys,
                                std::vector<ThetaSketch> *out_sketches) {
    (void)argc;
    for (int i = first_idx; i < first_idx + static_cast<int>(numkeys); i++) {
        ValkeyModuleKey *src = static_cast<ValkeyModuleKey *>(
            ValkeyModule_OpenKey(ctx, argv[i], VALKEYMODULE_READ));
        int t = ValkeyModule_KeyType(src);
        if (t == VALKEYMODULE_KEYTYPE_EMPTY) {
            out_sketches->push_back(ThetaSketch());
            continue;
        }
        if (ValkeyModule_ModuleTypeGetType(src) != ThetaType) {
            ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
            return 1;
        }
        ThetaObject *obj = static_cast<ThetaObject *>(
            ValkeyModule_ModuleTypeGetValue(src));
        out_sketches->push_back(obj->sketch);
    }
    return 0;
}

// --------------------------------------------------------------------------
// Command: SKETCH.THETA.CREATE key [lgK]
// --------------------------------------------------------------------------

static int Command_ThetaCreate(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                               int argc) {
    if (argc < 2 || argc > 3) return ValkeyModule_WrongArity(ctx);
    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY) {
        if (ValkeyModule_ModuleTypeGetType(key) != ThetaType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }
        return ValkeyModule_ReplyWithError(ctx, "ERR key already exists");
    }

    uint8_t lg_k = ThetaSketch::DEFAULT_LG_K;
    if (argc == 3) {
        long long val;
        if (ValkeyModule_StringToLongLong(argv[2], &val) != VALKEYMODULE_OK ||
            val < 5 || val > 21) {
            return ValkeyModule_ReplyWithError(ctx, "ERR lgK must be between 5 and 21");
        }
        lg_k = static_cast<uint8_t>(val);
    }

    ThetaObject *obj = new(std::nothrow) ThetaObject(lg_k);
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    ValkeyModule_ModuleTypeSetValue(key, ThetaType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.THETA.ADD key item [item ...]
// --------------------------------------------------------------------------

static int Command_ThetaAdd(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                            int argc) {
    if (argc < 3) return ValkeyModule_WrongArity(ctx);
    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != ThetaType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    ThetaObject *obj;
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        obj = new(std::nothrow) ThetaObject(ThetaSketch::DEFAULT_LG_K);
        if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
        ValkeyModule_ModuleTypeSetValue(key, ThetaType, obj);
    } else {
        obj = static_cast<ThetaObject *>(ValkeyModule_ModuleTypeGetValue(key));
    }

    for (int i = 2; i < argc; i++) {
        size_t item_len;
        const char *item_str = ValkeyModule_StringPtrLen(argv[i], &item_len);
        obj->sketch.update(item_str, item_len);
    }

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithLongLong(ctx, 1);
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.THETA.EST key
// --------------------------------------------------------------------------

static int Command_ThetaEst(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                            int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);
    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

    int type = ValkeyModule_KeyType(key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        ValkeyModule_ReplyWithStringBuffer(ctx, "0.00", 4);
        return VALKEYMODULE_OK;
    }
    if (ValkeyModule_ModuleTypeGetType(key) != ThetaType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    ThetaObject *obj = static_cast<ThetaObject *>(ValkeyModule_ModuleTypeGetValue(key));
    double estimate = obj->sketch.get_estimate();

    char buf[64];
    int len = snprintf(buf, sizeof(buf), "%.2f", estimate);
    ValkeyModule_ReplyWithStringBuffer(ctx, buf, static_cast<size_t>(len));
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.THETA.GETRAW key
// --------------------------------------------------------------------------

static int Command_ThetaGetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                               int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);
    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

    int type = ValkeyModule_KeyType(key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        ValkeyModule_ReplyWithNull(ctx);
        return VALKEYMODULE_OK;
    }
    if (ValkeyModule_ModuleTypeGetType(key) != ThetaType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    ThetaObject *obj = static_cast<ThetaObject *>(ValkeyModule_ModuleTypeGetValue(key));
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_ReplyWithStringBuffer(ctx,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.THETA.SETRAW key blob
// --------------------------------------------------------------------------

static int Command_ThetaSetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                               int argc) {
    if (argc != 3) return ValkeyModule_WrongArity(ctx);
    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != ThetaType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    size_t data_len;
    const char *data = ValkeyModule_StringPtrLen(argv[2], &data_len);

    ThetaObject *obj = new(std::nothrow) ThetaObject();
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");

    try {
        obj->sketch = ThetaSketch::deserialize(
            reinterpret_cast<const uint8_t *>(data), data_len);
    } catch (...) {
        delete obj;
        return ValkeyModule_ReplyWithError(ctx, "ERR invalid Theta sketch data");
    }

    ValkeyModule_ModuleTypeSetValue(key, ThetaType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.THETA.INFO key
// --------------------------------------------------------------------------

static int Command_ThetaInfo(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                             int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);
    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

    int type = ValkeyModule_KeyType(key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
    }
    if (ValkeyModule_ModuleTypeGetType(key) != ThetaType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    ThetaObject *obj = static_cast<ThetaObject *>(ValkeyModule_ModuleTypeGetValue(key));

    ValkeyModule_ReplyWithArray(ctx, 12);

    ValkeyModule_ReplyWithSimpleString(ctx, "algorithm");
    ValkeyModule_ReplyWithSimpleString(ctx, "theta");

    ValkeyModule_ReplyWithSimpleString(ctx, "lg_k");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_lg_k());

    ValkeyModule_ReplyWithSimpleString(ctx, "estimate");
    ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_estimate());

    ValkeyModule_ReplyWithSimpleString(ctx, "num_retained");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_num_retained());

    ValkeyModule_ReplyWithSimpleString(ctx, "theta");
    ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_theta_double());

    ValkeyModule_ReplyWithSimpleString(ctx, "is_empty");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.is_empty() ? 1 : 0);

    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.THETA.UNION dest numkeys key [key ...]
// --------------------------------------------------------------------------

static int Command_ThetaUnion(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                              int argc) {
    if (argc < 4) return ValkeyModule_WrongArity(ctx);
    ValkeyModule_AutoMemory(ctx);

    long long numkeys;
    if (ValkeyModule_StringToLongLong(argv[2], &numkeys) != VALKEYMODULE_OK ||
        numkeys < 1) {
        return ValkeyModule_ReplyWithError(ctx, "ERR invalid numkeys");
    }
    if (argc != 3 + static_cast<int>(numkeys)) {
        return ValkeyModule_WrongArity(ctx);
    }

    ValkeyModuleKey *dest = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));
    int dest_type = ValkeyModule_KeyType(dest);
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(dest) != ThetaType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    std::vector<ThetaSketch> inputs;
    if (collect_theta_inputs(ctx, argv, argc, 3, numkeys, &inputs) != 0) {
        return VALKEYMODULE_OK;
    }

    uint8_t lg_k = ThetaSketch::DEFAULT_LG_K;
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY) {
        ThetaObject *d = static_cast<ThetaObject *>(ValkeyModule_ModuleTypeGetValue(dest));
        lg_k = d->sketch.get_lg_k();
    } else {
        for (size_t i = 0; i < inputs.size(); i++) {
            if (!inputs[i].is_empty()) {
                lg_k = inputs[i].get_lg_k();
                break;
            }
        }
    }

    ThetaUnion u(lg_k);
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY) {
        ThetaObject *d = static_cast<ThetaObject *>(ValkeyModule_ModuleTypeGetValue(dest));
        u.update(d->sketch);
    }
    for (size_t i = 0; i < inputs.size(); i++) u.update(inputs[i]);

    ThetaSketch result = u.get_result();
    ThetaObject *new_obj = new(std::nothrow) ThetaObject(lg_k);
    if (!new_obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    new_obj->sketch = result;
    ValkeyModule_ModuleTypeSetValue(dest, ThetaType, new_obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.THETA.INTER dest numkeys key [key ...]
// --------------------------------------------------------------------------

static int Command_ThetaInter(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                              int argc) {
    if (argc < 4) return ValkeyModule_WrongArity(ctx);
    ValkeyModule_AutoMemory(ctx);

    long long numkeys;
    if (ValkeyModule_StringToLongLong(argv[2], &numkeys) != VALKEYMODULE_OK ||
        numkeys < 1) {
        return ValkeyModule_ReplyWithError(ctx, "ERR invalid numkeys");
    }
    if (argc != 3 + static_cast<int>(numkeys)) {
        return ValkeyModule_WrongArity(ctx);
    }

    ValkeyModuleKey *dest = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));
    int dest_type = ValkeyModule_KeyType(dest);
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(dest) != ThetaType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    std::vector<ThetaSketch> inputs;
    if (collect_theta_inputs(ctx, argv, argc, 3, numkeys, &inputs) != 0) {
        return VALKEYMODULE_OK;
    }

    ThetaIntersection inter;
    for (size_t i = 0; i < inputs.size(); i++) inter.update(inputs[i]);
    ThetaSketch result = inter.get_result();

    ThetaObject *new_obj = new(std::nothrow) ThetaObject();
    if (!new_obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    new_obj->sketch = result;
    ValkeyModule_ModuleTypeSetValue(dest, ThetaType, new_obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.THETA.DIFF dest keyA keyB
// --------------------------------------------------------------------------

static int Command_ThetaDiff(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                             int argc) {
    if (argc != 4) return ValkeyModule_WrongArity(ctx);
    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *dest = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));
    int dest_type = ValkeyModule_KeyType(dest);
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(dest) != ThetaType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    ThetaSketch a, b;
    for (int i = 2; i <= 3; i++) {
        ValkeyModuleKey *src = static_cast<ValkeyModuleKey *>(
            ValkeyModule_OpenKey(ctx, argv[i], VALKEYMODULE_READ));
        int t = ValkeyModule_KeyType(src);
        if (t == VALKEYMODULE_KEYTYPE_EMPTY) continue;
        if (ValkeyModule_ModuleTypeGetType(src) != ThetaType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }
        ThetaObject *obj = static_cast<ThetaObject *>(
            ValkeyModule_ModuleTypeGetValue(src));
        if (i == 2) a = obj->sketch;
        else b = obj->sketch;
    }

    ThetaAnotB op;
    ThetaSketch result = op.compute(a, b);

    ThetaObject *new_obj = new(std::nothrow) ThetaObject();
    if (!new_obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    new_obj->sketch = result;
    ValkeyModule_ModuleTypeSetValue(dest, ThetaType, new_obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Registration
// --------------------------------------------------------------------------

int ThetaType_Register(ValkeyModuleCtx *ctx) {
    ValkeyModuleTypeMethods tm = {
        VALKEYMODULE_TYPE_METHOD_VERSION,
        ThetaType_RdbLoad,
        ThetaType_RdbSave,
        ThetaType_AofRewrite,
        ThetaType_MemUsage,
        NULL,  // digest
        ThetaType_Free,
        NULL,  // aux_load
        NULL,  // aux_save
        0,     // aux_save_triggers
        NULL,  // free_effort
        NULL,  // unlink
        NULL,  // copy
        NULL,  // defrag
        NULL,  // mem_usage2
        NULL,  // free_effort2
        NULL,  // unlink2
        NULL,  // copy2
        NULL,  // aux_save2
    };

    ThetaType = ValkeyModule_CreateDataType(ctx, "sketchtht", 1, &tm);
    if (ThetaType == NULL) return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}

int ThetaCommands_Register(ValkeyModuleCtx *ctx) {
    if (ValkeyModule_CreateCommand(ctx, "sketch.theta.create", Command_ThetaCreate,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.theta.add", Command_ThetaAdd,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.theta.est", Command_ThetaEst,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.theta.getraw", Command_ThetaGetraw,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.theta.setraw", Command_ThetaSetraw,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.theta.info", Command_ThetaInfo,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.theta.union", Command_ThetaUnion,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.theta.inter", Command_ThetaInter,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.theta.diff", Command_ThetaDiff,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}
