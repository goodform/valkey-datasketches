#include "hll/hll.h"

#include <cmath>
#include <cstdio>
#include <new>
#include <vector>

#include "sketches/hll_sketch.h"

using datasketches::HllSketch;

struct HllObject {
    HllSketch sketch;
    HllObject() : sketch() {}
    explicit HllObject(uint8_t lg_k) : sketch(lg_k) {}
};

static ValkeyModuleType *HllType = NULL;

// --------------------------------------------------------------------------
// DataType callbacks
// --------------------------------------------------------------------------

static void HllType_Free(void *value) {
    delete static_cast<HllObject *>(value);
}

static void HllType_RdbSave(ValkeyModuleIO *rdb, void *value) {
    HllObject *obj = static_cast<HllObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_SaveUnsigned(rdb, 1);
    ValkeyModule_SaveStringBuffer(rdb,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

static void *HllType_RdbLoad(ValkeyModuleIO *rdb, int encver) {
    (void)encver;
    uint64_t mod_version = ValkeyModule_LoadUnsigned(rdb);
    if (mod_version != 1) return NULL;

    size_t len;
    char *buf = ValkeyModule_LoadStringBuffer(rdb, &len);
    if (!buf) return NULL;

    HllObject *obj = new(std::nothrow) HllObject();
    if (!obj) {
        ValkeyModule_Free(buf);
        return NULL;
    }

    try {
        obj->sketch = HllSketch::deserialize(
            reinterpret_cast<const uint8_t *>(buf), len);
    } catch (...) {
        delete obj;
        ValkeyModule_Free(buf);
        return NULL;
    }

    ValkeyModule_Free(buf);
    return obj;
}

static void HllType_AofRewrite(ValkeyModuleIO *aof, ValkeyModuleString *key,
                               void *value) {
    HllObject *obj = static_cast<HllObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_EmitAOF(aof, "SKETCH.HLL.SETRAW", "sb",
                         key,
                         reinterpret_cast<const char *>(bytes.data()),
                         static_cast<size_t>(bytes.size()));
}

static size_t HllType_MemUsage(const void *value) {
    const HllObject *obj = static_cast<const HllObject *>(value);
    return sizeof(HllObject) + obj->sketch.get_serialized_size_bytes();
}

// --------------------------------------------------------------------------
// Command: SKETCH.HLL.CREATE key [lgK]
// --------------------------------------------------------------------------

static int Command_HllCreate(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                             int argc) {
    if (argc < 2 || argc > 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY) {
        if (ValkeyModule_ModuleTypeGetType(key) != HllType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }
        return ValkeyModule_ReplyWithError(ctx, "ERR key already exists");
    }

    uint8_t lg_k = HllSketch::DEFAULT_LG_K;
    if (argc == 3) {
        long long val;
        if (ValkeyModule_StringToLongLong(argv[2], &val) != VALKEYMODULE_OK ||
            val < HllSketch::MIN_LG_K || val > HllSketch::MAX_LG_K) {
            return ValkeyModule_ReplyWithError(ctx, "ERR lgK must be between 4 and 21");
        }
        lg_k = static_cast<uint8_t>(val);
    }

    HllObject *obj = new(std::nothrow) HllObject(lg_k);
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    ValkeyModule_ModuleTypeSetValue(key, HllType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.HLL.ADD key item [item ...]
// --------------------------------------------------------------------------

static int Command_HllAdd(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                          int argc) {
    if (argc < 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != HllType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    HllObject *obj;
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        obj = new(std::nothrow) HllObject(HllSketch::DEFAULT_LG_K);
        if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
        ValkeyModule_ModuleTypeSetValue(key, HllType, obj);
    } else {
        obj = static_cast<HllObject *>(ValkeyModule_ModuleTypeGetValue(key));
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
// Command: SKETCH.HLL.MERGE destkey numkeys key [key ...]
// --------------------------------------------------------------------------

static int Command_HllMerge(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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

    ValkeyModuleKey *dest_key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int dest_type = ValkeyModule_KeyType(dest_key);
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(dest_key) != HllType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    uint8_t lg_k = HllSketch::DEFAULT_LG_K;
    bool lg_k_set = false;

    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY) {
        HllObject *dest_obj = static_cast<HllObject *>(
            ValkeyModule_ModuleTypeGetValue(dest_key));
        lg_k = dest_obj->sketch.get_lg_k();
        lg_k_set = true;
    } else {
        for (int i = 3; i < argc; i++) {
            ValkeyModuleKey *src = static_cast<ValkeyModuleKey *>(
                ValkeyModule_OpenKey(ctx, argv[i], VALKEYMODULE_READ));
            if (ValkeyModule_KeyType(src) == VALKEYMODULE_KEYTYPE_EMPTY) continue;
            if (ValkeyModule_ModuleTypeGetType(src) != HllType) {
                return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
            }
            HllObject *obj = static_cast<HllObject *>(
                ValkeyModule_ModuleTypeGetValue(src));
            lg_k = obj->sketch.get_lg_k();
            lg_k_set = true;
            break;
        }
    }

    HllSketch result(lg_k);

    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY) {
        HllObject *dest_obj = static_cast<HllObject *>(
            ValkeyModule_ModuleTypeGetValue(dest_key));
        result.merge(dest_obj->sketch);
    }

    for (int i = 3; i < argc; i++) {
        ValkeyModuleKey *src = static_cast<ValkeyModuleKey *>(
            ValkeyModule_OpenKey(ctx, argv[i], VALKEYMODULE_READ));
        int src_type = ValkeyModule_KeyType(src);
        if (src_type == VALKEYMODULE_KEYTYPE_EMPTY) continue;
        if (ValkeyModule_ModuleTypeGetType(src) != HllType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }
        HllObject *obj = static_cast<HllObject *>(
            ValkeyModule_ModuleTypeGetValue(src));
        if (obj->sketch.get_lg_k() != lg_k) {
            return ValkeyModule_ReplyWithError(ctx, "ERR lgK mismatch among sketches");
        }
        result.merge(obj->sketch);
    }

    (void)lg_k_set;

    HllObject *new_obj = new(std::nothrow) HllObject(lg_k);
    if (!new_obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    new_obj->sketch = result;
    ValkeyModule_ModuleTypeSetValue(dest_key, HllType, new_obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.HLL.EST key
// --------------------------------------------------------------------------

static int Command_HllEst(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
    if (ValkeyModule_ModuleTypeGetType(key) != HllType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    HllObject *obj = static_cast<HllObject *>(ValkeyModule_ModuleTypeGetValue(key));
    double estimate = obj->sketch.get_estimate();

    char buf[64];
    int len = snprintf(buf, sizeof(buf), "%.2f", estimate);
    ValkeyModule_ReplyWithStringBuffer(ctx, buf, static_cast<size_t>(len));
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.HLL.GETRAW key
// --------------------------------------------------------------------------

static int Command_HllGetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
    if (ValkeyModule_ModuleTypeGetType(key) != HllType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    HllObject *obj = static_cast<HllObject *>(ValkeyModule_ModuleTypeGetValue(key));
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_ReplyWithStringBuffer(ctx,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.HLL.SETRAW key blob
// --------------------------------------------------------------------------

static int Command_HllSetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                             int argc) {
    if (argc != 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != HllType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    size_t data_len;
    const char *data = ValkeyModule_StringPtrLen(argv[2], &data_len);

    HllObject *obj = new(std::nothrow) HllObject();
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");

    try {
        obj->sketch = HllSketch::deserialize(
            reinterpret_cast<const uint8_t *>(data), data_len);
    } catch (...) {
        delete obj;
        return ValkeyModule_ReplyWithError(ctx, "ERR invalid HLL sketch data");
    }

    ValkeyModule_ModuleTypeSetValue(key, HllType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.HLL.INFO key
// --------------------------------------------------------------------------

static int Command_HllInfo(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                           int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

    int type = ValkeyModule_KeyType(key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
    }
    if (ValkeyModule_ModuleTypeGetType(key) != HllType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    HllObject *obj = static_cast<HllObject *>(ValkeyModule_ModuleTypeGetValue(key));

    ValkeyModule_ReplyWithArray(ctx, 10);

    ValkeyModule_ReplyWithSimpleString(ctx, "algorithm");
    ValkeyModule_ReplyWithSimpleString(ctx, "hll");

    ValkeyModule_ReplyWithSimpleString(ctx, "lg_k");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_lg_k());

    ValkeyModule_ReplyWithSimpleString(ctx, "estimate");
    ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_estimate());

    ValkeyModule_ReplyWithSimpleString(ctx, "num_registers");
    ValkeyModule_ReplyWithLongLong(ctx,
        static_cast<long long>(obj->sketch.get_num_registers()));

    ValkeyModule_ReplyWithSimpleString(ctx, "is_empty");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.is_empty() ? 1 : 0);

    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Registration
// --------------------------------------------------------------------------

int HllType_Register(ValkeyModuleCtx *ctx) {
    ValkeyModuleTypeMethods tm = {
        VALKEYMODULE_TYPE_METHOD_VERSION,
        HllType_RdbLoad,
        HllType_RdbSave,
        HllType_AofRewrite,
        HllType_MemUsage,
        NULL,  // digest
        HllType_Free,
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

    HllType = ValkeyModule_CreateDataType(ctx, "sketchhll", 1, &tm);
    if (HllType == NULL) return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}

int HllCommands_Register(ValkeyModuleCtx *ctx) {
    if (ValkeyModule_CreateCommand(ctx, "sketch.hll.create", Command_HllCreate,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }
    if (ValkeyModule_CreateCommand(ctx, "sketch.hll.add", Command_HllAdd,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }
    if (ValkeyModule_CreateCommand(ctx, "sketch.hll.merge", Command_HllMerge,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }
    if (ValkeyModule_CreateCommand(ctx, "sketch.hll.est", Command_HllEst,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }
    if (ValkeyModule_CreateCommand(ctx, "sketch.hll.getraw", Command_HllGetraw,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }
    if (ValkeyModule_CreateCommand(ctx, "sketch.hll.setraw", Command_HllSetraw,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }
    if (ValkeyModule_CreateCommand(ctx, "sketch.hll.info", Command_HllInfo,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }
    return VALKEYMODULE_OK;
}
