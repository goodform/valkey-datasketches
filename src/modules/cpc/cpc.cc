#include "cpc/cpc.h"

#include <cmath>
#include <cstdio>
#include <new>
#include <vector>

#include "sketches/cpc_sketch.h"
#include "sketches/cpc_union.h"

using datasketches::CpcSketch;
using datasketches::CpcUnion;

struct CpcObject {
    CpcSketch sketch;
    CpcObject() : sketch() {}
    explicit CpcObject(uint8_t lg_k) : sketch(lg_k) {}
};

static ValkeyModuleType *CpcType = NULL;

// --------------------------------------------------------------------------
// DataType callbacks
// --------------------------------------------------------------------------

static void CpcType_Free(void *value) {
    delete static_cast<CpcObject *>(value);
}

static void CpcType_RdbSave(ValkeyModuleIO *rdb, void *value) {
    CpcObject *obj = static_cast<CpcObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_SaveUnsigned(rdb, 1);
    ValkeyModule_SaveStringBuffer(rdb,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

static void *CpcType_RdbLoad(ValkeyModuleIO *rdb, int encver) {
    (void)encver;
    uint64_t mod_version = ValkeyModule_LoadUnsigned(rdb);
    if (mod_version != 1) return NULL;

    size_t len;
    char *buf = ValkeyModule_LoadStringBuffer(rdb, &len);
    if (!buf) return NULL;

    CpcObject *obj = new(std::nothrow) CpcObject();
    if (!obj) {
        ValkeyModule_Free(buf);
        return NULL;
    }

    try {
        obj->sketch = CpcSketch::deserialize(
            reinterpret_cast<const uint8_t *>(buf), len);
    } catch (...) {
        delete obj;
        ValkeyModule_Free(buf);
        return NULL;
    }

    ValkeyModule_Free(buf);
    return obj;
}

static void CpcType_AofRewrite(ValkeyModuleIO *aof, ValkeyModuleString *key,
                               void *value) {
    CpcObject *obj = static_cast<CpcObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_EmitAOF(aof, "SKETCH.CPC.SETRAW", "sb",
                         key,
                         reinterpret_cast<const char *>(bytes.data()),
                         static_cast<size_t>(bytes.size()));
}

static size_t CpcType_MemUsage(const void *value) {
    const CpcObject *obj = static_cast<const CpcObject *>(value);
    return sizeof(CpcObject) + obj->sketch.get_serialized_size_bytes();
}

// --------------------------------------------------------------------------
// Command: SKETCH.CPC.CREATE key [lgK]
// --------------------------------------------------------------------------

static int Command_CpcCreate(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                             int argc) {
    if (argc < 2 || argc > 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY) {
        if (ValkeyModule_ModuleTypeGetType(key) != CpcType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }
        return ValkeyModule_ReplyWithError(ctx, "ERR key already exists");
    }

    uint8_t lg_k = CpcSketch::DEFAULT_LG_K;
    if (argc == 3) {
        long long val;
        if (ValkeyModule_StringToLongLong(argv[2], &val) != VALKEYMODULE_OK ||
            val < 4 || val > 21) {
            return ValkeyModule_ReplyWithError(ctx, "ERR lgK must be between 4 and 21");
        }
        lg_k = static_cast<uint8_t>(val);
    }

    CpcObject *obj = new(std::nothrow) CpcObject(lg_k);
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    ValkeyModule_ModuleTypeSetValue(key, CpcType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.CPC.ADD key item [item ...]
// --------------------------------------------------------------------------

static int Command_CpcAdd(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                          int argc) {
    if (argc < 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != CpcType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    CpcObject *obj;
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        obj = new(std::nothrow) CpcObject(CpcSketch::DEFAULT_LG_K);
        if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
        ValkeyModule_ModuleTypeSetValue(key, CpcType, obj);
    } else {
        obj = static_cast<CpcObject *>(ValkeyModule_ModuleTypeGetValue(key));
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
// Command: SKETCH.CPC.MERGE destkey numkeys key [key ...]
// --------------------------------------------------------------------------

static int Command_CpcMerge(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
        ValkeyModule_ModuleTypeGetType(dest_key) != CpcType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    uint8_t lg_k = CpcSketch::DEFAULT_LG_K;

    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY) {
        CpcObject *dest_obj = static_cast<CpcObject *>(
            ValkeyModule_ModuleTypeGetValue(dest_key));
        lg_k = dest_obj->sketch.get_lg_k();
    } else {
        for (int i = 3; i < argc; i++) {
            ValkeyModuleKey *src = static_cast<ValkeyModuleKey *>(
                ValkeyModule_OpenKey(ctx, argv[i], VALKEYMODULE_READ));
            if (ValkeyModule_KeyType(src) == VALKEYMODULE_KEYTYPE_EMPTY) continue;
            if (ValkeyModule_ModuleTypeGetType(src) != CpcType) {
                return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
            }
            CpcObject *obj = static_cast<CpcObject *>(
                ValkeyModule_ModuleTypeGetValue(src));
            lg_k = obj->sketch.get_lg_k();
            break;
        }
    }

    CpcUnion cpc_union(lg_k);

    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY) {
        CpcObject *dest_obj = static_cast<CpcObject *>(
            ValkeyModule_ModuleTypeGetValue(dest_key));
        cpc_union.update(dest_obj->sketch);
    }

    for (int i = 3; i < argc; i++) {
        ValkeyModuleKey *src = static_cast<ValkeyModuleKey *>(
            ValkeyModule_OpenKey(ctx, argv[i], VALKEYMODULE_READ));
        int src_type = ValkeyModule_KeyType(src);
        if (src_type == VALKEYMODULE_KEYTYPE_EMPTY) continue;
        if (ValkeyModule_ModuleTypeGetType(src) != CpcType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }
        CpcObject *obj = static_cast<CpcObject *>(
            ValkeyModule_ModuleTypeGetValue(src));
        cpc_union.update(obj->sketch);
    }

    CpcSketch result = cpc_union.get_result();
    CpcObject *new_obj = new(std::nothrow) CpcObject(lg_k);
    if (!new_obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    new_obj->sketch = result;
    ValkeyModule_ModuleTypeSetValue(dest_key, CpcType, new_obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.CPC.EST key
// --------------------------------------------------------------------------

static int Command_CpcEst(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
    if (ValkeyModule_ModuleTypeGetType(key) != CpcType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    CpcObject *obj = static_cast<CpcObject *>(ValkeyModule_ModuleTypeGetValue(key));
    double estimate = obj->sketch.get_estimate();

    char buf[64];
    int len = snprintf(buf, sizeof(buf), "%.2f", estimate);
    ValkeyModule_ReplyWithStringBuffer(ctx, buf, static_cast<size_t>(len));
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.CPC.GETRAW key
// --------------------------------------------------------------------------

static int Command_CpcGetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
    if (ValkeyModule_ModuleTypeGetType(key) != CpcType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    CpcObject *obj = static_cast<CpcObject *>(ValkeyModule_ModuleTypeGetValue(key));
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_ReplyWithStringBuffer(ctx,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.CPC.SETRAW key blob
// --------------------------------------------------------------------------

static int Command_CpcSetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                             int argc) {
    if (argc != 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != CpcType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    size_t data_len;
    const char *data = ValkeyModule_StringPtrLen(argv[2], &data_len);

    CpcObject *obj = new(std::nothrow) CpcObject();
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");

    try {
        obj->sketch = CpcSketch::deserialize(
            reinterpret_cast<const uint8_t *>(data), data_len);
    } catch (...) {
        delete obj;
        return ValkeyModule_ReplyWithError(ctx, "ERR invalid CPC sketch data");
    }

    ValkeyModule_ModuleTypeSetValue(key, CpcType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.CPC.INFO key
// --------------------------------------------------------------------------

static int Command_CpcInfo(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                           int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

    int type = ValkeyModule_KeyType(key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
    }
    if (ValkeyModule_ModuleTypeGetType(key) != CpcType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    CpcObject *obj = static_cast<CpcObject *>(ValkeyModule_ModuleTypeGetValue(key));

    ValkeyModule_ReplyWithArray(ctx, 10);

    ValkeyModule_ReplyWithSimpleString(ctx, "algorithm");
    ValkeyModule_ReplyWithSimpleString(ctx, "cpc");

    ValkeyModule_ReplyWithSimpleString(ctx, "lg_k");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_lg_k());

    ValkeyModule_ReplyWithSimpleString(ctx, "estimate");
    ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_estimate());

    ValkeyModule_ReplyWithSimpleString(ctx, "num_coupons");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_num_coupons());

    ValkeyModule_ReplyWithSimpleString(ctx, "is_empty");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.is_empty() ? 1 : 0);

    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Registration
// --------------------------------------------------------------------------

int CpcType_Register(ValkeyModuleCtx *ctx) {
    ValkeyModuleTypeMethods tm = {
        VALKEYMODULE_TYPE_METHOD_VERSION,
        CpcType_RdbLoad,
        CpcType_RdbSave,
        CpcType_AofRewrite,
        CpcType_MemUsage,
        NULL,  // digest
        CpcType_Free,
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

    CpcType = ValkeyModule_CreateDataType(ctx, "sketchcpc", 1, &tm);
    if (CpcType == NULL) return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}

int CpcCommands_Register(ValkeyModuleCtx *ctx) {
    if (ValkeyModule_CreateCommand(ctx, "sketch.cpc.create", Command_CpcCreate,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }

    if (ValkeyModule_CreateCommand(ctx, "sketch.cpc.add", Command_CpcAdd,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }

    if (ValkeyModule_CreateCommand(ctx, "sketch.cpc.merge", Command_CpcMerge,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }

    if (ValkeyModule_CreateCommand(ctx, "sketch.cpc.est", Command_CpcEst,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }

    if (ValkeyModule_CreateCommand(ctx, "sketch.cpc.getraw", Command_CpcGetraw,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }

    if (ValkeyModule_CreateCommand(ctx, "sketch.cpc.setraw", Command_CpcSetraw,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }

    if (ValkeyModule_CreateCommand(ctx, "sketch.cpc.info", Command_CpcInfo,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR) {
        return VALKEYMODULE_ERR;
    }

    return VALKEYMODULE_OK;
}
