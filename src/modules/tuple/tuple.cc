#include "tuple/tuple.h"

#include <new>
#include <vector>

#include "sketches/tuple_sketch.h"

using datasketches::TupleSketch;

struct TupleObject {
    TupleSketch sketch;
    TupleObject() : sketch() {}
    explicit TupleObject(uint8_t lg_k, uint64_t seed) : sketch(lg_k, seed) {}
};

static ValkeyModuleType *TupleType = NULL;

namespace {

static int OpenTupleKeyForRead(ValkeyModuleCtx *ctx, ValkeyModuleString *name,
                               ValkeyModuleKey **key, TupleObject **obj) {
    *key = static_cast<ValkeyModuleKey *>(ValkeyModule_OpenKey(ctx, name, VALKEYMODULE_READ));
    int type = ValkeyModule_KeyType(*key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        *obj = NULL;
        return VALKEYMODULE_OK;
    }
    if (ValkeyModule_ModuleTypeGetType(*key) != TupleType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }
    *obj = static_cast<TupleObject *>(ValkeyModule_ModuleTypeGetValue(*key));
    return VALKEYMODULE_OK;
}

}  // namespace

static void TupleType_Free(void *value) {
    delete static_cast<TupleObject *>(value);
}

static void TupleType_RdbSave(ValkeyModuleIO *rdb, void *value) {
    TupleObject *obj = static_cast<TupleObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_SaveUnsigned(rdb, 1);
    ValkeyModule_SaveStringBuffer(rdb,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

static void *TupleType_RdbLoad(ValkeyModuleIO *rdb, int encver) {
    (void)encver;
    uint64_t mod_version = ValkeyModule_LoadUnsigned(rdb);
    if (mod_version != 1) return NULL;

    size_t len;
    char *buf = ValkeyModule_LoadStringBuffer(rdb, &len);
    if (!buf) return NULL;

    TupleObject *obj = new(std::nothrow) TupleObject();
    if (!obj) {
        ValkeyModule_Free(buf);
        return NULL;
    }
    try {
        obj->sketch = TupleSketch::deserialize(
            reinterpret_cast<const uint8_t *>(buf), len);
    } catch (...) {
        delete obj;
        ValkeyModule_Free(buf);
        return NULL;
    }
    ValkeyModule_Free(buf);
    return obj;
}

static void TupleType_AofRewrite(ValkeyModuleIO *aof, ValkeyModuleString *key,
                                 void *value) {
    TupleObject *obj = static_cast<TupleObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_EmitAOF(aof, "SKETCH.TUPLE.SETRAW", "sb",
                         key,
                         reinterpret_cast<const char *>(bytes.data()),
                         static_cast<size_t>(bytes.size()));
}

static size_t TupleType_MemUsage(const void *value) {
    const TupleObject *obj = static_cast<const TupleObject *>(value);
    return sizeof(TupleObject) + obj->sketch.get_serialized_size_bytes();
}

static int Command_TupleCreate(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc < 2 || argc > 4) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY) {
        if (ValkeyModule_ModuleTypeGetType(key) != TupleType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }
        return ValkeyModule_ReplyWithError(ctx, "ERR key already exists");
    }

    uint8_t lg_k = TupleSketch::DEFAULT_LG_K;
    uint64_t seed = TupleSketch::DEFAULT_SEED;
    if (argc >= 3) {
        long long val;
        if (ValkeyModule_StringToLongLong(argv[2], &val) != VALKEYMODULE_OK ||
            val < TupleSketch::MIN_LG_K || val > TupleSketch::MAX_LG_K) {
            return ValkeyModule_ReplyWithError(ctx, "ERR lgK must be between 4 and 21");
        }
        lg_k = static_cast<uint8_t>(val);
    }
    if (argc == 4) {
        long long val;
        if (ValkeyModule_StringToLongLong(argv[3], &val) != VALKEYMODULE_OK || val < 0) {
            return ValkeyModule_ReplyWithError(ctx, "ERR seed must be a non-negative integer");
        }
        seed = static_cast<uint64_t>(val);
    }

    TupleObject *obj = new(std::nothrow) TupleObject(lg_k, seed);
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    ValkeyModule_ModuleTypeSetValue(key, TupleType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

static int Command_TupleAdd(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 4) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != TupleType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    TupleObject *obj;
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        obj = new(std::nothrow) TupleObject(TupleSketch::DEFAULT_LG_K, TupleSketch::DEFAULT_SEED);
        if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
        ValkeyModule_ModuleTypeSetValue(key, TupleType, obj);
    } else {
        obj = static_cast<TupleObject *>(ValkeyModule_ModuleTypeGetValue(key));
    }

    size_t item_len;
    const char *item = ValkeyModule_StringPtrLen(argv[2], &item_len);
    double value;
    if (ValkeyModule_StringToDouble(argv[3], &value) != VALKEYMODULE_OK) {
        return ValkeyModule_ReplyWithError(ctx, "ERR value is not a valid double");
    }

    obj->sketch.update(std::string(item, item_len), value);
    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithLongLong(ctx, 1);
    return VALKEYMODULE_OK;
}

static int Command_TupleEst(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *key;
    TupleObject *obj;
    int rc = OpenTupleKeyForRead(ctx, argv[1], &key, &obj);
    if (rc != VALKEYMODULE_OK) return rc;
    if (ValkeyModule_KeyType(key) == VALKEYMODULE_KEYTYPE_EMPTY) {
        ValkeyModule_ReplyWithDouble(ctx, 0.0);
        return VALKEYMODULE_OK;
    }
    ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_estimate());
    return VALKEYMODULE_OK;
}

static int Command_TupleEstsum(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *key;
    TupleObject *obj;
    int rc = OpenTupleKeyForRead(ctx, argv[1], &key, &obj);
    if (rc != VALKEYMODULE_OK) return rc;
    if (ValkeyModule_KeyType(key) == VALKEYMODULE_KEYTYPE_EMPTY) {
        ValkeyModule_ReplyWithDouble(ctx, 0.0);
        return VALKEYMODULE_OK;
    }
    ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_est_sum());
    return VALKEYMODULE_OK;
}

static int Command_TupleGetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *key;
    TupleObject *obj;
    int rc = OpenTupleKeyForRead(ctx, argv[1], &key, &obj);
    if (rc != VALKEYMODULE_OK) return rc;
    if (ValkeyModule_KeyType(key) == VALKEYMODULE_KEYTYPE_EMPTY) {
        ValkeyModule_ReplyWithNull(ctx);
        return VALKEYMODULE_OK;
    }
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_ReplyWithStringBuffer(ctx,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
    return VALKEYMODULE_OK;
}

static int Command_TupleSetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != TupleType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    size_t data_len;
    const char *data = ValkeyModule_StringPtrLen(argv[2], &data_len);

    TupleObject *obj = new(std::nothrow) TupleObject();
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    try {
        obj->sketch = TupleSketch::deserialize(
            reinterpret_cast<const uint8_t *>(data), data_len);
    } catch (...) {
        delete obj;
        return ValkeyModule_ReplyWithError(ctx, "ERR invalid tuple sketch data");
    }
    ValkeyModule_ModuleTypeSetValue(key, TupleType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

static int Command_TupleInfo(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *key;
    TupleObject *obj;
    int rc = OpenTupleKeyForRead(ctx, argv[1], &key, &obj);
    if (rc != VALKEYMODULE_OK) return rc;
    if (ValkeyModule_KeyType(key) == VALKEYMODULE_KEYTYPE_EMPTY) {
        return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
    }

    ValkeyModule_ReplyWithArray(ctx, 14);
    ValkeyModule_ReplyWithSimpleString(ctx, "algorithm");
    ValkeyModule_ReplyWithSimpleString(ctx, "tuple");
    ValkeyModule_ReplyWithSimpleString(ctx, "lg_k");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_lg_k());
    ValkeyModule_ReplyWithSimpleString(ctx, "seed");
    ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(obj->sketch.get_seed()));
    ValkeyModule_ReplyWithSimpleString(ctx, "estimate");
    ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_estimate());
    ValkeyModule_ReplyWithSimpleString(ctx, "est_sum");
    ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_est_sum());
    ValkeyModule_ReplyWithSimpleString(ctx, "num_entries");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_num_entries());
    ValkeyModule_ReplyWithSimpleString(ctx, "is_empty");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.is_empty() ? 1 : 0);
    return VALKEYMODULE_OK;
}

static int Command_TupleUnion(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 4) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *dest_key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));
    int dest_type = ValkeyModule_KeyType(dest_key);
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(dest_key) != TupleType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    ValkeyModuleKey *lhs_key;
    TupleObject *lhs_obj;
    int rc = OpenTupleKeyForRead(ctx, argv[2], &lhs_key, &lhs_obj);
    if (rc != VALKEYMODULE_OK) return rc;
    ValkeyModuleKey *rhs_key;
    TupleObject *rhs_obj;
    rc = OpenTupleKeyForRead(ctx, argv[3], &rhs_key, &rhs_obj);
    if (rc != VALKEYMODULE_OK) return rc;

    TupleSketch lhs;
    if (lhs_obj != NULL) lhs = lhs_obj->sketch;
    TupleSketch rhs;
    if (rhs_obj != NULL) rhs = rhs_obj->sketch;
    TupleSketch result = lhs.get_union(rhs);

    TupleObject *new_obj = new(std::nothrow) TupleObject(result.get_lg_k(), result.get_seed());
    if (!new_obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    new_obj->sketch = result;
    ValkeyModule_ModuleTypeSetValue(dest_key, TupleType, new_obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

static int Command_TupleInter(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 4) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *dest_key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));
    int dest_type = ValkeyModule_KeyType(dest_key);
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(dest_key) != TupleType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    ValkeyModuleKey *lhs_key;
    TupleObject *lhs_obj;
    int rc = OpenTupleKeyForRead(ctx, argv[2], &lhs_key, &lhs_obj);
    if (rc != VALKEYMODULE_OK) return rc;
    ValkeyModuleKey *rhs_key;
    TupleObject *rhs_obj;
    rc = OpenTupleKeyForRead(ctx, argv[3], &rhs_key, &rhs_obj);
    if (rc != VALKEYMODULE_OK) return rc;

    TupleSketch lhs;
    if (lhs_obj != NULL) lhs = lhs_obj->sketch;
    TupleSketch rhs;
    if (rhs_obj != NULL) rhs = rhs_obj->sketch;
    TupleSketch result = lhs.get_intersection(rhs);

    TupleObject *new_obj = new(std::nothrow) TupleObject(result.get_lg_k(), result.get_seed());
    if (!new_obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    new_obj->sketch = result;
    ValkeyModule_ModuleTypeSetValue(dest_key, TupleType, new_obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

static int Command_TupleDiff(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 4) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *dest_key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));
    int dest_type = ValkeyModule_KeyType(dest_key);
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(dest_key) != TupleType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    ValkeyModuleKey *lhs_key;
    TupleObject *lhs_obj;
    int rc = OpenTupleKeyForRead(ctx, argv[2], &lhs_key, &lhs_obj);
    if (rc != VALKEYMODULE_OK) return rc;
    ValkeyModuleKey *rhs_key;
    TupleObject *rhs_obj;
    rc = OpenTupleKeyForRead(ctx, argv[3], &rhs_key, &rhs_obj);
    if (rc != VALKEYMODULE_OK) return rc;

    TupleSketch lhs;
    if (lhs_obj != NULL) lhs = lhs_obj->sketch;
    TupleSketch rhs;
    if (rhs_obj != NULL) rhs = rhs_obj->sketch;
    TupleSketch result = lhs.get_difference(rhs);

    TupleObject *new_obj = new(std::nothrow) TupleObject(result.get_lg_k(), result.get_seed());
    if (!new_obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    new_obj->sketch = result;
    ValkeyModule_ModuleTypeSetValue(dest_key, TupleType, new_obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

int TupleType_Register(ValkeyModuleCtx *ctx) {
    ValkeyModuleTypeMethods tm = {
        VALKEYMODULE_TYPE_METHOD_VERSION,
        TupleType_RdbLoad,
        TupleType_RdbSave,
        TupleType_AofRewrite,
        TupleType_MemUsage,
        NULL,
        TupleType_Free,
        NULL,
        NULL,
        0,
        NULL,
        NULL,
        NULL,
        NULL,
        NULL,
        NULL,
        NULL,
        NULL,
        NULL,
    };

    TupleType = ValkeyModule_CreateDataType(ctx, "sketchtpl", 1, &tm);
    if (TupleType == NULL) return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}

int TupleCommands_Register(ValkeyModuleCtx *ctx) {
    if (ValkeyModule_CreateCommand(ctx, "sketch.tuple.create", Command_TupleCreate,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.tuple.add", Command_TupleAdd,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.tuple.est", Command_TupleEst,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.tuple.estsum", Command_TupleEstsum,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.tuple.getraw", Command_TupleGetraw,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.tuple.setraw", Command_TupleSetraw,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.tuple.info", Command_TupleInfo,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.tuple.union", Command_TupleUnion,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.tuple.inter", Command_TupleInter,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.tuple.diff", Command_TupleDiff,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}
