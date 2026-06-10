#include "reservoir/reservoir.h"

#include <cstdint>
#include <new>
#include <string>
#include <vector>

#include "sketches/reservoir_sketch.h"

using datasketches::ReservoirSketch;

struct ReservoirObject {
    ReservoirSketch sketch;
    ReservoirObject() : sketch() {}
    explicit ReservoirObject(uint32_t k) : sketch(k) {}
};

static ValkeyModuleType *ReservoirType = NULL;

// --------------------------------------------------------------------------
// DataType callbacks
// --------------------------------------------------------------------------

static void ReservoirType_Free(void *value) {
    delete static_cast<ReservoirObject *>(value);
}

static void ReservoirType_RdbSave(ValkeyModuleIO *rdb, void *value) {
    ReservoirObject *obj = static_cast<ReservoirObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_SaveUnsigned(rdb, 1);
    ValkeyModule_SaveStringBuffer(rdb,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

static void *ReservoirType_RdbLoad(ValkeyModuleIO *rdb, int encver) {
    (void)encver;
    uint64_t mod_version = ValkeyModule_LoadUnsigned(rdb);
    if (mod_version != 1) return NULL;

    size_t len;
    char *buf = ValkeyModule_LoadStringBuffer(rdb, &len);
    if (!buf) return NULL;

    ReservoirObject *obj = new(std::nothrow) ReservoirObject();
    if (!obj) {
        ValkeyModule_Free(buf);
        return NULL;
    }
    try {
        obj->sketch = ReservoirSketch::deserialize(
            reinterpret_cast<const uint8_t *>(buf), len);
    } catch (...) {
        delete obj;
        ValkeyModule_Free(buf);
        return NULL;
    }
    ValkeyModule_Free(buf);
    return obj;
}

static void ReservoirType_AofRewrite(ValkeyModuleIO *aof, ValkeyModuleString *key,
                                     void *value) {
    ReservoirObject *obj = static_cast<ReservoirObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_EmitAOF(aof, "SKETCH.RESERVOIR.SETRAW", "sb",
                         key,
                         reinterpret_cast<const char *>(bytes.data()),
                         static_cast<size_t>(bytes.size()));
}

static size_t ReservoirType_MemUsage(const void *value) {
    const ReservoirObject *obj = static_cast<const ReservoirObject *>(value);
    return sizeof(ReservoirObject) + obj->sketch.get_serialized_size_bytes();
}

// --------------------------------------------------------------------------
// Command: SKETCH.RESERVOIR.CREATE key [k]
// --------------------------------------------------------------------------

static int Command_ReservoirCreate(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                   int argc) {
    if (argc < 2 || argc > 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY) {
        if (ValkeyModule_ModuleTypeGetType(key) != ReservoirType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }
        return ValkeyModule_ReplyWithError(ctx, "ERR key already exists");
    }

    uint32_t k = ReservoirSketch::DEFAULT_K;
    if (argc == 3) {
        long long val;
        if (ValkeyModule_StringToLongLong(argv[2], &val) != VALKEYMODULE_OK ||
            val < static_cast<long long>(ReservoirSketch::MIN_K) ||
            val > static_cast<long long>(ReservoirSketch::MAX_K)) {
            return ValkeyModule_ReplyWithError(ctx,
                "ERR k must be between 1 and 1000000");
        }
        k = static_cast<uint32_t>(val);
    }

    ReservoirObject *obj = new(std::nothrow) ReservoirObject(k);
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    ValkeyModule_ModuleTypeSetValue(key, ReservoirType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.RESERVOIR.INFO key
// --------------------------------------------------------------------------

static int Command_ReservoirInfo(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                 int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

    int type = ValkeyModule_KeyType(key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
    }
    if (ValkeyModule_ModuleTypeGetType(key) != ReservoirType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    ReservoirObject *obj = static_cast<ReservoirObject *>(
        ValkeyModule_ModuleTypeGetValue(key));

    ValkeyModule_ReplyWithArray(ctx, 10);

    ValkeyModule_ReplyWithSimpleString(ctx, "algorithm");
    ValkeyModule_ReplyWithSimpleString(ctx, "reservoir");

    ValkeyModule_ReplyWithSimpleString(ctx, "k");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_k());

    ValkeyModule_ReplyWithSimpleString(ctx, "n");
    ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(obj->sketch.get_n()));

    ValkeyModule_ReplyWithSimpleString(ctx, "num_samples");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_num_samples());

    ValkeyModule_ReplyWithSimpleString(ctx, "is_empty");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.is_empty() ? 1 : 0);

    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.RESERVOIR.ADD key item [item ...]
// --------------------------------------------------------------------------

static int Command_ReservoirAdd(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                int argc) {
    if (argc < 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != ReservoirType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    ReservoirObject *obj;
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        obj = new(std::nothrow) ReservoirObject(ReservoirSketch::DEFAULT_K);
        if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
        ValkeyModule_ModuleTypeSetValue(key, ReservoirType, obj);
    } else {
        obj = static_cast<ReservoirObject *>(ValkeyModule_ModuleTypeGetValue(key));
    }

    for (int i = 2; i < argc; i++) {
        size_t item_len;
        const char *item_str = ValkeyModule_StringPtrLen(argv[i], &item_len);
        obj->sketch.update(item_str, item_len);
    }

    // Replicate as a deterministic SETRAW so replicas converge despite
    // randomized sampling decisions on the primary.
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_Replicate(ctx, "SKETCH.RESERVOIR.SETRAW", "sb",
                           argv[1],
                           reinterpret_cast<const char *>(bytes.data()),
                           static_cast<size_t>(bytes.size()));

    ValkeyModule_ReplyWithLongLong(ctx, 1);
    return VALKEYMODULE_OK;
}

static int Command_ReservoirSample(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                   int argc) {
    if (argc != 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

    int type = ValkeyModule_KeyType(key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        ValkeyModule_ReplyWithArray(ctx, 0);
        return VALKEYMODULE_OK;
    }
    if (ValkeyModule_ModuleTypeGetType(key) != ReservoirType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    long long n;
    if (ValkeyModule_StringToLongLong(argv[2], &n) != VALKEYMODULE_OK || n < 0) {
        return ValkeyModule_ReplyWithError(ctx, "ERR n must be a non-negative integer");
    }

    ReservoirObject *obj = static_cast<ReservoirObject *>(
        ValkeyModule_ModuleTypeGetValue(key));
    uint32_t req = (n > static_cast<long long>(UINT32_MAX))
                       ? UINT32_MAX
                       : static_cast<uint32_t>(n);
    auto out = obj->sketch.sample(req);

    ValkeyModule_ReplyWithArray(ctx, out.size());
    for (const auto &s : out) {
        ValkeyModule_ReplyWithStringBuffer(ctx, s.data(), s.size());
    }
    return VALKEYMODULE_OK;
}

static int Command_ReservoirGetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
    if (ValkeyModule_ModuleTypeGetType(key) != ReservoirType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    ReservoirObject *obj = static_cast<ReservoirObject *>(
        ValkeyModule_ModuleTypeGetValue(key));
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_ReplyWithStringBuffer(ctx,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
    return VALKEYMODULE_OK;
}

static int Command_ReservoirSetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                   int argc) {
    if (argc != 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != ReservoirType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    size_t data_len;
    const char *data = ValkeyModule_StringPtrLen(argv[2], &data_len);

    ReservoirObject *obj = new(std::nothrow) ReservoirObject();
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    try {
        obj->sketch = ReservoirSketch::deserialize(
            reinterpret_cast<const uint8_t *>(data), data_len);
    } catch (...) {
        delete obj;
        return ValkeyModule_ReplyWithError(ctx,
            "ERR invalid reservoir sketch data");
    }
    ValkeyModule_ModuleTypeSetValue(key, ReservoirType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Registration
// --------------------------------------------------------------------------

int ReservoirType_Register(ValkeyModuleCtx *ctx) {
    ValkeyModuleTypeMethods tm = {
        VALKEYMODULE_TYPE_METHOD_VERSION,
        ReservoirType_RdbLoad,
        ReservoirType_RdbSave,
        ReservoirType_AofRewrite,
        ReservoirType_MemUsage,
        NULL,  // digest
        ReservoirType_Free,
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
    // Data type names must be exactly 9 characters (Valkey requirement).
    ReservoirType = ValkeyModule_CreateDataType(ctx, "sketchrsv", 1, &tm);
    if (ReservoirType == NULL) return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}

int ReservoirCommands_Register(ValkeyModuleCtx *ctx) {
    if (ValkeyModule_CreateCommand(ctx, "sketch.reservoir.create",
            Command_ReservoirCreate, "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.reservoir.add",
            Command_ReservoirAdd, "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.reservoir.sample",
            Command_ReservoirSample, "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.reservoir.getraw",
            Command_ReservoirGetraw, "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.reservoir.setraw",
            Command_ReservoirSetraw, "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.reservoir.info",
            Command_ReservoirInfo, "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}
