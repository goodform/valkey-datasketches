#include "tdigest/tdigest.h"

#include <new>
#include <vector>

#include "sketches/tdigest_sketch.h"

using datasketches::TdigestSketch;

struct TdigestObject {
    TdigestSketch sketch;
    TdigestObject() : sketch() {}
    explicit TdigestObject(uint32_t compression) : sketch(compression) {}
};

static ValkeyModuleType *TdigestType = NULL;

static void TdigestType_Free(void *value) {
    delete static_cast<TdigestObject *>(value);
}

static void TdigestType_RdbSave(ValkeyModuleIO *rdb, void *value) {
    TdigestObject *obj = static_cast<TdigestObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_SaveUnsigned(rdb, 1);
    ValkeyModule_SaveStringBuffer(rdb,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

static void *TdigestType_RdbLoad(ValkeyModuleIO *rdb, int encver) {
    (void)encver;
    uint64_t mod_version = ValkeyModule_LoadUnsigned(rdb);
    if (mod_version != 1) return NULL;

    size_t len;
    char *buf = ValkeyModule_LoadStringBuffer(rdb, &len);
    if (!buf) return NULL;

    TdigestObject *obj = new(std::nothrow) TdigestObject();
    if (!obj) {
        ValkeyModule_Free(buf);
        return NULL;
    }
    try {
        obj->sketch = TdigestSketch::deserialize(
            reinterpret_cast<const uint8_t *>(buf), len);
    } catch (...) {
        delete obj;
        ValkeyModule_Free(buf);
        return NULL;
    }
    ValkeyModule_Free(buf);
    return obj;
}

static void TdigestType_AofRewrite(ValkeyModuleIO *aof, ValkeyModuleString *key,
                                   void *value) {
    TdigestObject *obj = static_cast<TdigestObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_EmitAOF(aof, "SKETCH.TDIGEST.SETRAW", "sb",
                         key,
                         reinterpret_cast<const char *>(bytes.data()),
                         static_cast<size_t>(bytes.size()));
}

static size_t TdigestType_MemUsage(const void *value) {
    const TdigestObject *obj = static_cast<const TdigestObject *>(value);
    return sizeof(TdigestObject) + obj->sketch.get_serialized_size_bytes();
}

static int Command_TdigestCreate(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc < 2 || argc > 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY) {
        if (ValkeyModule_ModuleTypeGetType(key) != TdigestType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }
        return ValkeyModule_ReplyWithError(ctx, "ERR key already exists");
    }

    uint32_t compression = TdigestSketch::DEFAULT_COMPRESSION;
    if (argc == 3) {
        long long val;
        if (ValkeyModule_StringToLongLong(argv[2], &val) != VALKEYMODULE_OK ||
            val < static_cast<long long>(TdigestSketch::MIN_COMPRESSION) ||
            val > static_cast<long long>(TdigestSketch::MAX_COMPRESSION)) {
            return ValkeyModule_ReplyWithError(ctx,
                "ERR compression must be between 10 and 1000");
        }
        compression = static_cast<uint32_t>(val);
    }

    TdigestObject *obj = new(std::nothrow) TdigestObject(compression);
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    ValkeyModule_ModuleTypeSetValue(key, TdigestType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

static int Command_TdigestAdd(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc < 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != TdigestType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    TdigestObject *obj;
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        obj = new(std::nothrow) TdigestObject(TdigestSketch::DEFAULT_COMPRESSION);
        if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
        ValkeyModule_ModuleTypeSetValue(key, TdigestType, obj);
    } else {
        obj = static_cast<TdigestObject *>(ValkeyModule_ModuleTypeGetValue(key));
    }

    for (int i = 2; i < argc; i++) {
        double value;
        if (ValkeyModule_StringToDouble(argv[i], &value) != VALKEYMODULE_OK) {
            return ValkeyModule_ReplyWithError(ctx, "ERR value is not a valid double");
        }
        obj->sketch.update(value);
    }

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithLongLong(ctx, 1);
    return VALKEYMODULE_OK;
}

static int Command_TdigestMerge(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc < 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *dest_key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int dest_type = ValkeyModule_KeyType(dest_key);
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(dest_key) != TdigestType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    uint32_t compression = TdigestSketch::DEFAULT_COMPRESSION;
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY) {
        TdigestObject *dest_obj = static_cast<TdigestObject *>(
            ValkeyModule_ModuleTypeGetValue(dest_key));
        compression = dest_obj->sketch.get_compression();
    }

    TdigestSketch result(compression);
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY) {
        TdigestObject *dest_obj = static_cast<TdigestObject *>(
            ValkeyModule_ModuleTypeGetValue(dest_key));
        result.merge(dest_obj->sketch);
    }

    for (int i = 2; i < argc; i++) {
        ValkeyModuleKey *src_key = static_cast<ValkeyModuleKey *>(
            ValkeyModule_OpenKey(ctx, argv[i], VALKEYMODULE_READ));
        int src_type = ValkeyModule_KeyType(src_key);
        if (src_type == VALKEYMODULE_KEYTYPE_EMPTY) continue;
        if (ValkeyModule_ModuleTypeGetType(src_key) != TdigestType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }
        TdigestObject *src_obj = static_cast<TdigestObject *>(
            ValkeyModule_ModuleTypeGetValue(src_key));
        result.merge(src_obj->sketch);
    }

    TdigestObject *new_obj = new(std::nothrow) TdigestObject(result.get_compression());
    if (!new_obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    new_obj->sketch = result;
    ValkeyModule_ModuleTypeSetValue(dest_key, TdigestType, new_obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

static int Command_TdigestQuantile(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc < 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

    int type = ValkeyModule_KeyType(key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
    }
    if (ValkeyModule_ModuleTypeGetType(key) != TdigestType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    TdigestObject *obj = static_cast<TdigestObject *>(ValkeyModule_ModuleTypeGetValue(key));
    if (obj->sketch.is_empty()) {
        ValkeyModule_ReplyWithArray(ctx, 0);
        return VALKEYMODULE_OK;
    }

    for (int i = 2; i < argc; i++) {
        double rank;
        if (ValkeyModule_StringToDouble(argv[i], &rank) != VALKEYMODULE_OK ||
            rank < 0.0 || rank > 1.0) {
            return ValkeyModule_ReplyWithError(ctx, "ERR rank must be between 0 and 1");
        }
    }

    ValkeyModule_ReplyWithArray(ctx, argc - 2);
    for (int i = 2; i < argc; i++) {
        double rank;
        ValkeyModule_StringToDouble(argv[i], &rank);
        ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_quantile(rank));
    }
    return VALKEYMODULE_OK;
}

static int Command_TdigestGetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

    int type = ValkeyModule_KeyType(key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        ValkeyModule_ReplyWithNull(ctx);
        return VALKEYMODULE_OK;
    }
    if (ValkeyModule_ModuleTypeGetType(key) != TdigestType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    TdigestObject *obj = static_cast<TdigestObject *>(ValkeyModule_ModuleTypeGetValue(key));
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_ReplyWithStringBuffer(ctx,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
    return VALKEYMODULE_OK;
}

static int Command_TdigestSetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != TdigestType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    size_t data_len;
    const char *data = ValkeyModule_StringPtrLen(argv[2], &data_len);

    TdigestObject *obj = new(std::nothrow) TdigestObject();
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    try {
        obj->sketch = TdigestSketch::deserialize(
            reinterpret_cast<const uint8_t *>(data), data_len);
    } catch (...) {
        delete obj;
        return ValkeyModule_ReplyWithError(ctx, "ERR invalid TDigest sketch data");
    }

    ValkeyModule_ModuleTypeSetValue(key, TdigestType, obj);
    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

static int Command_TdigestInfo(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

    int type = ValkeyModule_KeyType(key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
    }
    if (ValkeyModule_ModuleTypeGetType(key) != TdigestType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    TdigestObject *obj = static_cast<TdigestObject *>(ValkeyModule_ModuleTypeGetValue(key));

    ValkeyModule_ReplyWithArray(ctx, 12);
    ValkeyModule_ReplyWithSimpleString(ctx, "algorithm");
    ValkeyModule_ReplyWithSimpleString(ctx, "tdigest");
    ValkeyModule_ReplyWithSimpleString(ctx, "compression");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_compression());
    ValkeyModule_ReplyWithSimpleString(ctx, "n");
    ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(obj->sketch.get_n()));
    ValkeyModule_ReplyWithSimpleString(ctx, "min");
    ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_min_value());
    ValkeyModule_ReplyWithSimpleString(ctx, "max");
    ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_max_value());
    ValkeyModule_ReplyWithSimpleString(ctx, "is_empty");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.is_empty() ? 1 : 0);
    return VALKEYMODULE_OK;
}

int TdigestType_Register(ValkeyModuleCtx *ctx) {
    ValkeyModuleTypeMethods tm = {
        VALKEYMODULE_TYPE_METHOD_VERSION,
        TdigestType_RdbLoad,
        TdigestType_RdbSave,
        TdigestType_AofRewrite,
        TdigestType_MemUsage,
        NULL,
        TdigestType_Free,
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

    TdigestType = ValkeyModule_CreateDataType(ctx, "sketchtdg", 1, &tm);
    if (TdigestType == NULL) return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}

int TdigestCommands_Register(ValkeyModuleCtx *ctx) {
    if (ValkeyModule_CreateCommand(ctx, "sketch.tdigest.create", Command_TdigestCreate,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.tdigest.add", Command_TdigestAdd,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.tdigest.merge", Command_TdigestMerge,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.tdigest.quantile", Command_TdigestQuantile,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.tdigest.getraw", Command_TdigestGetraw,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.tdigest.setraw", Command_TdigestSetraw,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.tdigest.info", Command_TdigestInfo,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}
