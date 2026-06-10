#include "longsketch/longsketch.h"

#include <cstdint>
#include <new>
#include <string>
#include <vector>

#include "sketches/longsketch_sketch.h"

using datasketches::LongSketchSketch;

struct LongsketchObject {
    LongSketchSketch sketch;
    LongsketchObject() : sketch() {}
    explicit LongsketchObject(uint32_t max_map_size) : sketch(max_map_size) {}
};

static ValkeyModuleType *LongsketchType = NULL;

// --------------------------------------------------------------------------
// DataType callbacks
// --------------------------------------------------------------------------

static void LongsketchType_Free(void *value) {
    delete static_cast<LongsketchObject *>(value);
}

static void LongsketchType_RdbSave(ValkeyModuleIO *rdb, void *value) {
    LongsketchObject *obj = static_cast<LongsketchObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_SaveUnsigned(rdb, 1);
    ValkeyModule_SaveStringBuffer(rdb,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

static void *LongsketchType_RdbLoad(ValkeyModuleIO *rdb, int encver) {
    (void)encver;
    uint64_t mod_version = ValkeyModule_LoadUnsigned(rdb);
    if (mod_version != 1) return NULL;

    size_t len;
    char *buf = ValkeyModule_LoadStringBuffer(rdb, &len);
    if (!buf) return NULL;

    LongsketchObject *obj = new(std::nothrow) LongsketchObject();
    if (!obj) {
        ValkeyModule_Free(buf);
        return NULL;
    }
    try {
        obj->sketch = LongSketchSketch::deserialize(
            reinterpret_cast<const uint8_t *>(buf), len);
    } catch (...) {
        delete obj;
        ValkeyModule_Free(buf);
        return NULL;
    }
    ValkeyModule_Free(buf);
    return obj;
}

static void LongsketchType_AofRewrite(ValkeyModuleIO *aof, ValkeyModuleString *key,
                                       void *value) {
    LongsketchObject *obj = static_cast<LongsketchObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_EmitAOF(aof, "SKETCH.LONGSKETCH.SETRAW", "sb",
                         key,
                         reinterpret_cast<const char *>(bytes.data()),
                         static_cast<size_t>(bytes.size()));
}

static size_t LongsketchType_MemUsage(const void *value) {
    const LongsketchObject *obj = static_cast<const LongsketchObject *>(value);
    return sizeof(LongsketchObject) + obj->sketch.get_serialized_size_bytes();
}

// --------------------------------------------------------------------------
// Command: SKETCH.LONGSKETCH.CREATE key [maxMapSize]
// --------------------------------------------------------------------------

static int Command_LongsketchCreate(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                    int argc) {
    if (argc < 2 || argc > 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY) {
        if (ValkeyModule_ModuleTypeGetType(key) != LongsketchType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }
        return ValkeyModule_ReplyWithError(ctx, "ERR key already exists");
    }

    uint32_t max_map_size = LongSketchSketch::DEFAULT_MAX_MAP_SIZE;
    if (argc == 3) {
        long long val;
        if (ValkeyModule_StringToLongLong(argv[2], &val) != VALKEYMODULE_OK ||
            val < static_cast<long long>(LongSketchSketch::MIN_MAX_MAP_SIZE) ||
            val > static_cast<long long>(LongSketchSketch::MAX_MAX_MAP_SIZE)) {
            return ValkeyModule_ReplyWithError(ctx,
                "ERR maxMapSize must be between 8 and 65536");
        }
        max_map_size = static_cast<uint32_t>(val);
    }

    LongsketchObject *obj = new(std::nothrow) LongsketchObject(max_map_size);
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    ValkeyModule_ModuleTypeSetValue(key, LongsketchType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.LONGSKETCH.ADD key value [value ...]
// --------------------------------------------------------------------------

static int Command_LongsketchAdd(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                 int argc) {
    if (argc < 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != LongsketchType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    LongsketchObject *obj;
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        obj = new(std::nothrow) LongsketchObject(LongSketchSketch::DEFAULT_MAX_MAP_SIZE);
        if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
        ValkeyModule_ModuleTypeSetValue(key, LongsketchType, obj);
    } else {
        obj = static_cast<LongsketchObject *>(ValkeyModule_ModuleTypeGetValue(key));
    }

    for (int i = 2; i < argc; i++) {
        long long val;
        if (ValkeyModule_StringToLongLong(argv[i], &val) != VALKEYMODULE_OK) {
            return ValkeyModule_ReplyWithError(ctx,
                "ERR value must be a valid integer");
        }
        obj->sketch.update(static_cast<int64_t>(val));
    }

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithLongLong(ctx, 1);
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.LONGSKETCH.MERGE dest src [src ...]
// --------------------------------------------------------------------------

static int Command_LongsketchMerge(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                   int argc) {
    if (argc < 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *dest_key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int dest_type = ValkeyModule_KeyType(dest_key);
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(dest_key) != LongsketchType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    LongsketchObject *dest_obj;
    if (dest_type == VALKEYMODULE_KEYTYPE_EMPTY) {
        dest_obj = new(std::nothrow) LongsketchObject(LongSketchSketch::DEFAULT_MAX_MAP_SIZE);
        if (!dest_obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
        ValkeyModule_ModuleTypeSetValue(dest_key, LongsketchType, dest_obj);
    } else {
        dest_obj = static_cast<LongsketchObject *>(
            ValkeyModule_ModuleTypeGetValue(dest_key));
    }

    for (int i = 2; i < argc; i++) {
        ValkeyModuleKey *src_key = static_cast<ValkeyModuleKey *>(
            ValkeyModule_OpenKey(ctx, argv[i], VALKEYMODULE_READ));

        int src_type = ValkeyModule_KeyType(src_key);
        if (src_type == VALKEYMODULE_KEYTYPE_EMPTY) continue;
        if (ValkeyModule_ModuleTypeGetType(src_key) != LongsketchType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }

        LongsketchObject *src_obj = static_cast<LongsketchObject *>(
            ValkeyModule_ModuleTypeGetValue(src_key));
        dest_obj->sketch.merge(src_obj->sketch);
    }

    // Replicate as SETRAW since merge result depends on source data
    std::vector<uint8_t> bytes = dest_obj->sketch.serialize();
    ValkeyModule_Replicate(ctx, "SKETCH.LONGSKETCH.SETRAW", "sb",
                           argv[1],
                           reinterpret_cast<const char *>(bytes.data()),
                           static_cast<size_t>(bytes.size()));

    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.LONGSKETCH.TOPK key k
// --------------------------------------------------------------------------

static int Command_LongsketchTopk(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
    if (ValkeyModule_ModuleTypeGetType(key) != LongsketchType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    long long k;
    if (ValkeyModule_StringToLongLong(argv[2], &k) != VALKEYMODULE_OK || k < 1) {
        return ValkeyModule_ReplyWithError(ctx, "ERR k must be a positive integer");
    }

    LongsketchObject *obj = static_cast<LongsketchObject *>(
        ValkeyModule_ModuleTypeGetValue(key));
    auto results = obj->sketch.get_top_k(static_cast<uint32_t>(k));

    // Return flat array: [value1, est1, lb1, ub1, value2, est2, lb2, ub2, ...]
    ValkeyModule_ReplyWithArray(ctx, results.size() * 4);
    for (const auto& fe : results) {
        ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(fe.value));
        ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(fe.estimate));
        ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(fe.lower_bound));
        ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(fe.upper_bound));
    }
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.LONGSKETCH.FREQ key item
// --------------------------------------------------------------------------

static int Command_LongsketchFreq(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                  int argc) {
    if (argc != 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

    int type = ValkeyModule_KeyType(key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        ValkeyModule_ReplyWithArray(ctx, 3);
        ValkeyModule_ReplyWithLongLong(ctx, 0);
        ValkeyModule_ReplyWithLongLong(ctx, 0);
        ValkeyModule_ReplyWithLongLong(ctx, 0);
        return VALKEYMODULE_OK;
    }
    if (ValkeyModule_ModuleTypeGetType(key) != LongsketchType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    long long item;
    if (ValkeyModule_StringToLongLong(argv[2], &item) != VALKEYMODULE_OK) {
        return ValkeyModule_ReplyWithError(ctx, "ERR item must be a valid integer");
    }

    LongsketchObject *obj = static_cast<LongsketchObject *>(
        ValkeyModule_ModuleTypeGetValue(key));
    auto fe = obj->sketch.get_freq(static_cast<int64_t>(item));

    ValkeyModule_ReplyWithArray(ctx, 3);
    ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(fe.estimate));
    ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(fe.lower_bound));
    ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(fe.upper_bound));
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.LONGSKETCH.GETRAW key
// --------------------------------------------------------------------------

static int Command_LongsketchGetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
    if (ValkeyModule_ModuleTypeGetType(key) != LongsketchType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    LongsketchObject *obj = static_cast<LongsketchObject *>(
        ValkeyModule_ModuleTypeGetValue(key));
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_ReplyWithStringBuffer(ctx,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.LONGSKETCH.SETRAW key data
// --------------------------------------------------------------------------

static int Command_LongsketchSetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                    int argc) {
    if (argc != 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != LongsketchType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    size_t data_len;
    const char *data = ValkeyModule_StringPtrLen(argv[2], &data_len);

    LongsketchObject *obj = new(std::nothrow) LongsketchObject();
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    try {
        obj->sketch = LongSketchSketch::deserialize(
            reinterpret_cast<const uint8_t *>(data), data_len);
    } catch (...) {
        delete obj;
        return ValkeyModule_ReplyWithError(ctx,
            "ERR invalid longsketch data");
    }
    ValkeyModule_ModuleTypeSetValue(key, LongsketchType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.LONGSKETCH.INFO key
// --------------------------------------------------------------------------

static int Command_LongsketchInfo(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                  int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

    int type = ValkeyModule_KeyType(key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
    }
    if (ValkeyModule_ModuleTypeGetType(key) != LongsketchType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    LongsketchObject *obj = static_cast<LongsketchObject *>(
        ValkeyModule_ModuleTypeGetValue(key));

    ValkeyModule_ReplyWithArray(ctx, 12);

    ValkeyModule_ReplyWithSimpleString(ctx, "algorithm");
    ValkeyModule_ReplyWithSimpleString(ctx, "longsketch");

    ValkeyModule_ReplyWithSimpleString(ctx, "max_map_size");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_max_map_size());

    ValkeyModule_ReplyWithSimpleString(ctx, "total_weight");
    ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(obj->sketch.get_total_weight()));

    ValkeyModule_ReplyWithSimpleString(ctx, "num_entries");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_num_entries());

    ValkeyModule_ReplyWithSimpleString(ctx, "offset");
    ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(obj->sketch.get_offset()));

    ValkeyModule_ReplyWithSimpleString(ctx, "is_empty");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.is_empty() ? 1 : 0);

    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Registration
// --------------------------------------------------------------------------

int LongsketchType_Register(ValkeyModuleCtx *ctx) {
    ValkeyModuleTypeMethods tm = {
        VALKEYMODULE_TYPE_METHOD_VERSION,
        LongsketchType_RdbLoad,
        LongsketchType_RdbSave,
        LongsketchType_AofRewrite,
        LongsketchType_MemUsage,
        NULL,  // digest
        LongsketchType_Free,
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
    LongsketchType = ValkeyModule_CreateDataType(ctx, "sketchlng", 1, &tm);
    if (LongsketchType == NULL) return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}

int LongsketchCommands_Register(ValkeyModuleCtx *ctx) {
    if (ValkeyModule_CreateCommand(ctx, "sketch.longsketch.create",
            Command_LongsketchCreate, "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.longsketch.add",
            Command_LongsketchAdd, "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.longsketch.merge",
            Command_LongsketchMerge, "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.longsketch.topk",
            Command_LongsketchTopk, "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.longsketch.freq",
            Command_LongsketchFreq, "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.longsketch.getraw",
            Command_LongsketchGetraw, "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.longsketch.setraw",
            Command_LongsketchSetraw, "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.longsketch.info",
            Command_LongsketchInfo, "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}
