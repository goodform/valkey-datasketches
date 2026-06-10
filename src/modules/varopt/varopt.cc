#include "varopt/varopt.h"

#include <new>
#include <vector>

#include "sketches/varopt_sketch.h"

using datasketches::VaroptSketch;

struct VaroptObject {
    VaroptSketch sketch;
    VaroptObject() : sketch() {}
    explicit VaroptObject(uint32_t capacity) : sketch(capacity) {}
};

static ValkeyModuleType *VaroptType = NULL;

namespace {

static int OpenVaroptKeyForRead(ValkeyModuleCtx *ctx, ValkeyModuleString *name,
                                ValkeyModuleKey **key, VaroptObject **obj) {
    *key = static_cast<ValkeyModuleKey *>(ValkeyModule_OpenKey(ctx, name, VALKEYMODULE_READ));
    int type = ValkeyModule_KeyType(*key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        *obj = NULL;
        return VALKEYMODULE_OK;
    }
    if (ValkeyModule_ModuleTypeGetType(*key) != VaroptType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }
    *obj = static_cast<VaroptObject *>(ValkeyModule_ModuleTypeGetValue(*key));
    return VALKEYMODULE_OK;
}

}  // namespace

static void VaroptType_Free(void *value) {
    delete static_cast<VaroptObject *>(value);
}

static void VaroptType_RdbSave(ValkeyModuleIO *rdb, void *value) {
    VaroptObject *obj = static_cast<VaroptObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_SaveUnsigned(rdb, 1);
    ValkeyModule_SaveStringBuffer(rdb,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

static void *VaroptType_RdbLoad(ValkeyModuleIO *rdb, int encver) {
    (void)encver;
    uint64_t mod_version = ValkeyModule_LoadUnsigned(rdb);
    if (mod_version != 1) return NULL;

    size_t len;
    char *buf = ValkeyModule_LoadStringBuffer(rdb, &len);
    if (!buf) return NULL;

    VaroptObject *obj = new(std::nothrow) VaroptObject();
    if (!obj) {
        ValkeyModule_Free(buf);
        return NULL;
    }
    try {
        obj->sketch = VaroptSketch::deserialize(
            reinterpret_cast<const uint8_t *>(buf), len);
    } catch (...) {
        delete obj;
        ValkeyModule_Free(buf);
        return NULL;
    }
    ValkeyModule_Free(buf);
    return obj;
}

static void VaroptType_AofRewrite(ValkeyModuleIO *aof, ValkeyModuleString *key,
                                  void *value) {
    VaroptObject *obj = static_cast<VaroptObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_EmitAOF(aof, "SKETCH.VAROPT.SETRAW", "sb",
                         key,
                         reinterpret_cast<const char *>(bytes.data()),
                         static_cast<size_t>(bytes.size()));
}

static size_t VaroptType_MemUsage(const void *value) {
    const VaroptObject *obj = static_cast<const VaroptObject *>(value);
    return sizeof(VaroptObject) + obj->sketch.get_serialized_size_bytes();
}

static int Command_VaroptCreate(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc < 2 || argc > 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY) {
        if (ValkeyModule_ModuleTypeGetType(key) != VaroptType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }
        return ValkeyModule_ReplyWithError(ctx, "ERR key already exists");
    }

    uint32_t capacity = VaroptSketch::DEFAULT_CAPACITY;
    if (argc == 3) {
        long long val;
        if (ValkeyModule_StringToLongLong(argv[2], &val) != VALKEYMODULE_OK ||
            val < static_cast<long long>(VaroptSketch::MIN_CAPACITY) ||
            val > static_cast<long long>(VaroptSketch::MAX_CAPACITY)) {
            return ValkeyModule_ReplyWithError(ctx,
                "ERR capacity must be between 1 and 1000000");
        }
        capacity = static_cast<uint32_t>(val);
    }

    VaroptObject *obj = new(std::nothrow) VaroptObject(capacity);
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    ValkeyModule_ModuleTypeSetValue(key, VaroptType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

static int Command_VaroptAdd(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 4) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != VaroptType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    VaroptObject *obj;
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        obj = new(std::nothrow) VaroptObject(VaroptSketch::DEFAULT_CAPACITY);
        if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
        ValkeyModule_ModuleTypeSetValue(key, VaroptType, obj);
    } else {
        obj = static_cast<VaroptObject *>(ValkeyModule_ModuleTypeGetValue(key));
    }

    size_t item_len;
    const char *item = ValkeyModule_StringPtrLen(argv[2], &item_len);
    double weight;
    if (ValkeyModule_StringToDouble(argv[3], &weight) != VALKEYMODULE_OK || !(weight > 0.0)) {
        return ValkeyModule_ReplyWithError(ctx, "ERR weight must be a positive double");
    }

    try {
        obj->sketch.update(std::string(item, item_len), weight);
    } catch (...) {
        return ValkeyModule_ReplyWithError(ctx, "ERR failed to update VarOpt sketch");
    }

    // Replicate as a deterministic SETRAW so replicas converge despite
    // randomized sampling decisions on the primary.
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_Replicate(ctx, "SKETCH.VAROPT.SETRAW", "sb",
                           argv[1],
                           reinterpret_cast<const char *>(bytes.data()),
                           static_cast<size_t>(bytes.size()));
    ValkeyModule_ReplyWithLongLong(ctx, 1);
    return VALKEYMODULE_OK;
}

static int Command_VaroptMerge(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc < 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *dest_key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));
    int dest_type = ValkeyModule_KeyType(dest_key);
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(dest_key) != VaroptType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    uint32_t capacity = VaroptSketch::DEFAULT_CAPACITY;
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY) {
        VaroptObject *dest_obj = static_cast<VaroptObject *>(
            ValkeyModule_ModuleTypeGetValue(dest_key));
        capacity = dest_obj->sketch.get_capacity();
    }

    VaroptSketch result(capacity);
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY) {
        VaroptObject *dest_obj = static_cast<VaroptObject *>(
            ValkeyModule_ModuleTypeGetValue(dest_key));
        result.merge(dest_obj->sketch);
    }

    for (int i = 2; i < argc; i++) {
        ValkeyModuleKey *src_key;
        VaroptObject *src_obj;
        int rc = OpenVaroptKeyForRead(ctx, argv[i], &src_key, &src_obj);
        if (rc != VALKEYMODULE_OK) return rc;
        if (src_obj == NULL) continue;
        result.merge(src_obj->sketch);
    }

    VaroptObject *new_obj = new(std::nothrow) VaroptObject(result.get_capacity());
    if (!new_obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    new_obj->sketch = result;
    ValkeyModule_ModuleTypeSetValue(dest_key, VaroptType, new_obj);

    // Replicate as a deterministic SETRAW so replicas converge despite
    // randomized sampling decisions on the primary.
    std::vector<uint8_t> bytes = new_obj->sketch.serialize();
    ValkeyModule_Replicate(ctx, "SKETCH.VAROPT.SETRAW", "sb",
                           argv[1],
                           reinterpret_cast<const char *>(bytes.data()),
                           static_cast<size_t>(bytes.size()));
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

static int Command_VaroptSample(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *key;
    VaroptObject *obj;
    int rc = OpenVaroptKeyForRead(ctx, argv[1], &key, &obj);
    if (rc != VALKEYMODULE_OK) return rc;

    long long requested;
    if (ValkeyModule_StringToLongLong(argv[2], &requested) != VALKEYMODULE_OK || requested < 0) {
        return ValkeyModule_ReplyWithError(ctx, "ERR sample size must be a non-negative integer");
    }

    if (obj == NULL) {
        ValkeyModule_ReplyWithArray(ctx, 0);
        return VALKEYMODULE_OK;
    }

    std::vector<std::string> items = obj->sketch.sample(static_cast<uint32_t>(requested));
    ValkeyModule_ReplyWithArray(ctx, items.size());
    for (size_t i = 0; i < items.size(); i++) {
        ValkeyModule_ReplyWithStringBuffer(ctx, items[i].data(), items[i].size());
    }
    return VALKEYMODULE_OK;
}

static int Command_VaroptGetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *key;
    VaroptObject *obj;
    int rc = OpenVaroptKeyForRead(ctx, argv[1], &key, &obj);
    if (rc != VALKEYMODULE_OK) return rc;
    if (obj == NULL) {
        ValkeyModule_ReplyWithNull(ctx);
        return VALKEYMODULE_OK;
    }

    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_ReplyWithStringBuffer(ctx,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
    return VALKEYMODULE_OK;
}

static int Command_VaroptSetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));
    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != VaroptType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    size_t data_len;
    const char *data = ValkeyModule_StringPtrLen(argv[2], &data_len);

    VaroptObject *obj = new(std::nothrow) VaroptObject();
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    try {
        obj->sketch = VaroptSketch::deserialize(
            reinterpret_cast<const uint8_t *>(data), data_len);
    } catch (...) {
        delete obj;
        return ValkeyModule_ReplyWithError(ctx, "ERR invalid VarOpt sketch data");
    }

    ValkeyModule_ModuleTypeSetValue(key, VaroptType, obj);
    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

static int Command_VaroptInfo(ValkeyModuleCtx *ctx, ValkeyModuleString **argv, int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *key;
    VaroptObject *obj;
    int rc = OpenVaroptKeyForRead(ctx, argv[1], &key, &obj);
    if (rc != VALKEYMODULE_OK) return rc;
    if (obj == NULL) {
        return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
    }

    ValkeyModule_ReplyWithArray(ctx, 14);
    ValkeyModule_ReplyWithSimpleString(ctx, "algorithm");
    ValkeyModule_ReplyWithSimpleString(ctx, "varopt");
    ValkeyModule_ReplyWithSimpleString(ctx, "capacity");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_capacity());
    ValkeyModule_ReplyWithSimpleString(ctx, "n");
    ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(obj->sketch.get_n()));
    ValkeyModule_ReplyWithSimpleString(ctx, "num_samples");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_num_samples());
    ValkeyModule_ReplyWithSimpleString(ctx, "total_weight");
    ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_total_weight());
    ValkeyModule_ReplyWithSimpleString(ctx, "is_empty");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.is_empty() ? 1 : 0);
    ValkeyModule_ReplyWithSimpleString(ctx, "retained_items");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_num_samples());
    return VALKEYMODULE_OK;
}

int VaroptType_Register(ValkeyModuleCtx *ctx) {
    ValkeyModuleTypeMethods tm = {
        VALKEYMODULE_TYPE_METHOD_VERSION,
        VaroptType_RdbLoad,
        VaroptType_RdbSave,
        VaroptType_AofRewrite,
        VaroptType_MemUsage,
        NULL,
        VaroptType_Free,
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

    VaroptType = ValkeyModule_CreateDataType(ctx, "sketchvop", 1, &tm);
    if (VaroptType == NULL) return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}

int VaroptCommands_Register(ValkeyModuleCtx *ctx) {
    if (ValkeyModule_CreateCommand(ctx, "sketch.varopt.create", Command_VaroptCreate,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.varopt.add", Command_VaroptAdd,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.varopt.merge", Command_VaroptMerge,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.varopt.sample", Command_VaroptSample,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.varopt.getraw", Command_VaroptGetraw,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.varopt.setraw", Command_VaroptSetraw,
                                   "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.varopt.info", Command_VaroptInfo,
                                   "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}
