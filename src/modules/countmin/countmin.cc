#include "countmin/countmin.h"

#include <cstdint>
#include <new>
#include <string>
#include <vector>

#include "sketches/countmin_sketch.h"

using datasketches::CountMinSketch;

struct CountminObject {
    CountMinSketch sketch;
    CountminObject() : sketch() {}
    CountminObject(uint32_t width, uint32_t depth) : sketch(width, depth) {}
};

static ValkeyModuleType *CountminType = NULL;

static void CountminType_Free(void *value) {
    delete static_cast<CountminObject *>(value);
}

static void CountminType_RdbSave(ValkeyModuleIO *rdb, void *value) {
    CountminObject *obj = static_cast<CountminObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_SaveUnsigned(rdb, 1);
    ValkeyModule_SaveStringBuffer(rdb,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

static void *CountminType_RdbLoad(ValkeyModuleIO *rdb, int encver) {
    (void)encver;
    uint64_t mod_version = ValkeyModule_LoadUnsigned(rdb);
    if (mod_version != 1) return NULL;
    size_t len;
    char *buf = ValkeyModule_LoadStringBuffer(rdb, &len);
    if (!buf) return NULL;
    CountminObject *obj = new(std::nothrow) CountminObject();
    if (!obj) { ValkeyModule_Free(buf); return NULL; }
    try {
        obj->sketch = CountMinSketch::deserialize(
            reinterpret_cast<const uint8_t *>(buf), len);
    } catch (...) {
        delete obj;
        ValkeyModule_Free(buf);
        return NULL;
    }
    ValkeyModule_Free(buf);
    return obj;
}

static void CountminType_AofRewrite(ValkeyModuleIO *aof, ValkeyModuleString *key,
                                    void *value) {
    CountminObject *obj = static_cast<CountminObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_EmitAOF(aof, "SKETCH.CMS.SETRAW", "sb", key,
                         reinterpret_cast<const char *>(bytes.data()),
                         static_cast<size_t>(bytes.size()));
}

static size_t CountminType_MemUsage(const void *value) {
    const CountminObject *obj = static_cast<const CountminObject *>(value);
    return sizeof(CountminObject) + obj->sketch.get_serialized_size_bytes();
}

// SKETCH.CMS.CREATE key [width depth]
static int Command_CountminCreate(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                  int argc) {
    if (argc != 2 && argc != 4) return ValkeyModule_WrongArity(ctx);
    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));
    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY) {
        if (ValkeyModule_ModuleTypeGetType(key) != CountminType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }
        return ValkeyModule_ReplyWithError(ctx, "ERR key already exists");
    }
    uint32_t width = CountMinSketch::DEFAULT_WIDTH;
    uint32_t depth = CountMinSketch::DEFAULT_DEPTH;
    if (argc == 4) {
        long long w, d;
        if (ValkeyModule_StringToLongLong(argv[2], &w) != VALKEYMODULE_OK ||
            w < static_cast<long long>(CountMinSketch::MIN_WIDTH) ||
            w > static_cast<long long>(CountMinSketch::MAX_WIDTH)) {
            return ValkeyModule_ReplyWithError(ctx,
                "ERR width must be between 16 and 67108864");
        }
        if (ValkeyModule_StringToLongLong(argv[3], &d) != VALKEYMODULE_OK ||
            d < static_cast<long long>(CountMinSketch::MIN_DEPTH) ||
            d > static_cast<long long>(CountMinSketch::MAX_DEPTH)) {
            return ValkeyModule_ReplyWithError(ctx,
                "ERR depth must be between 1 and 32");
        }
        width = static_cast<uint32_t>(w);
        depth = static_cast<uint32_t>(d);
    }
    CountminObject *obj = new(std::nothrow) CountminObject(width, depth);
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    ValkeyModule_ModuleTypeSetValue(key, CountminType, obj);
    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// SKETCH.CMS.ADD key item [item ...]
static int Command_CountminAdd(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                               int argc) {
    if (argc < 3) return ValkeyModule_WrongArity(ctx);
    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));
    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != CountminType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }
    CountminObject *obj;
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        obj = new(std::nothrow) CountminObject();
        if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
        ValkeyModule_ModuleTypeSetValue(key, CountminType, obj);
    } else {
        obj = static_cast<CountminObject *>(ValkeyModule_ModuleTypeGetValue(key));
    }
    for (int i = 2; i < argc; i++) {
        size_t item_len;
        const char *item = ValkeyModule_StringPtrLen(argv[i], &item_len);
        obj->sketch.update(item, item_len);
    }
    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithLongLong(ctx, argc - 2);
    return VALKEYMODULE_OK;
}

// SKETCH.CMS.EST key item [item ...]
static int Command_CountminEst(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                               int argc) {
    if (argc < 3) return ValkeyModule_WrongArity(ctx);
    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));
    int type = ValkeyModule_KeyType(key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        ValkeyModule_ReplyWithArray(ctx, argc - 2);
        for (int i = 2; i < argc; i++) ValkeyModule_ReplyWithLongLong(ctx, 0);
        return VALKEYMODULE_OK;
    }
    if (ValkeyModule_ModuleTypeGetType(key) != CountminType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }
    CountminObject *obj = static_cast<CountminObject *>(
        ValkeyModule_ModuleTypeGetValue(key));
    ValkeyModule_ReplyWithArray(ctx, argc - 2);
    for (int i = 2; i < argc; i++) {
        size_t item_len;
        const char *item = ValkeyModule_StringPtrLen(argv[i], &item_len);
        ValkeyModule_ReplyWithLongLong(ctx,
            static_cast<long long>(obj->sketch.get_estimate(item, item_len)));
    }
    return VALKEYMODULE_OK;
}

// SKETCH.CMS.MERGE dest numkeys src [src ...]
static int Command_CountminMerge(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                 int argc) {
    if (argc < 4) return ValkeyModule_WrongArity(ctx);
    ValkeyModule_AutoMemory(ctx);
    long long numkeys;
    if (ValkeyModule_StringToLongLong(argv[2], &numkeys) != VALKEYMODULE_OK ||
        numkeys < 1) {
        return ValkeyModule_ReplyWithError(ctx, "ERR numkeys must be a positive integer");
    }
    if (argc != 3 + static_cast<int>(numkeys)) {
        return ValkeyModule_ReplyWithError(ctx, "ERR numkeys does not match arguments");
    }
    ValkeyModuleKey *dest_key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));
    int dest_type = ValkeyModule_KeyType(dest_key);
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(dest_key) != CountminType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }
    CountminObject *dest_obj = NULL;
    bool dest_initialized = (dest_type != VALKEYMODULE_KEYTYPE_EMPTY);
    if (dest_initialized) {
        dest_obj = static_cast<CountminObject *>(
            ValkeyModule_ModuleTypeGetValue(dest_key));
    }
    for (int i = 3; i < argc; i++) {
        ValkeyModuleKey *src_key = static_cast<ValkeyModuleKey *>(
            ValkeyModule_OpenKey(ctx, argv[i], VALKEYMODULE_READ));
        int src_type = ValkeyModule_KeyType(src_key);
        if (src_type == VALKEYMODULE_KEYTYPE_EMPTY) continue;
        if (ValkeyModule_ModuleTypeGetType(src_key) != CountminType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }
        CountminObject *src_obj = static_cast<CountminObject *>(
            ValkeyModule_ModuleTypeGetValue(src_key));
        if (!dest_initialized) {
            dest_obj = new(std::nothrow) CountminObject(
                src_obj->sketch.get_width(), src_obj->sketch.get_depth());
            if (!dest_obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
            ValkeyModule_ModuleTypeSetValue(dest_key, CountminType, dest_obj);
            dest_initialized = true;
        }
        try {
            dest_obj->sketch.merge(src_obj->sketch);
        } catch (...) {
            return ValkeyModule_ReplyWithError(ctx,
                "ERR sketches have incompatible dimensions");
        }
    }
    if (!dest_initialized) {
        return ValkeyModule_ReplyWithError(ctx, "ERR no source sketches found");
    }
    std::vector<uint8_t> bytes = dest_obj->sketch.serialize();
    ValkeyModule_Replicate(ctx, "SKETCH.CMS.SETRAW", "sb", argv[1],
                           reinterpret_cast<const char *>(bytes.data()),
                           static_cast<size_t>(bytes.size()));
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// SKETCH.CMS.INFO key
static int Command_CountminInfo(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);
    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));
    int type = ValkeyModule_KeyType(key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
    }
    if (ValkeyModule_ModuleTypeGetType(key) != CountminType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }
    CountminObject *obj = static_cast<CountminObject *>(
        ValkeyModule_ModuleTypeGetValue(key));
    ValkeyModule_ReplyWithArray(ctx, 12);
    ValkeyModule_ReplyWithSimpleString(ctx, "algorithm");
    ValkeyModule_ReplyWithSimpleString(ctx, "countmin");
    ValkeyModule_ReplyWithSimpleString(ctx, "width");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_width());
    ValkeyModule_ReplyWithSimpleString(ctx, "depth");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_depth());
    ValkeyModule_ReplyWithSimpleString(ctx, "seed");
    ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(CountMinSketch::SEED));
    ValkeyModule_ReplyWithSimpleString(ctx, "total_weight");
    ValkeyModule_ReplyWithLongLong(ctx,
        static_cast<long long>(obj->sketch.get_total_weight()));
    ValkeyModule_ReplyWithSimpleString(ctx, "is_empty");
    ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.is_empty() ? 1 : 0);
    return VALKEYMODULE_OK;
}

// SKETCH.CMS.GETRAW key
static int Command_CountminGetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
    if (ValkeyModule_ModuleTypeGetType(key) != CountminType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }
    CountminObject *obj = static_cast<CountminObject *>(
        ValkeyModule_ModuleTypeGetValue(key));
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_ReplyWithStringBuffer(ctx,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
    return VALKEYMODULE_OK;
}

// SKETCH.CMS.SETRAW key data
static int Command_CountminSetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                  int argc) {
    if (argc != 3) return ValkeyModule_WrongArity(ctx);
    ValkeyModule_AutoMemory(ctx);
    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));
    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != CountminType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }
    size_t data_len;
    const char *data = ValkeyModule_StringPtrLen(argv[2], &data_len);
    CountminObject *obj = new(std::nothrow) CountminObject();
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    try {
        obj->sketch = CountMinSketch::deserialize(
            reinterpret_cast<const uint8_t *>(data), data_len);
    } catch (...) {
        delete obj;
        return ValkeyModule_ReplyWithError(ctx, "ERR invalid countmin data");
    }
    ValkeyModule_ModuleTypeSetValue(key, CountminType, obj);
    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

int CountminType_Register(ValkeyModuleCtx *ctx) {
    ValkeyModuleTypeMethods tm = {
        VALKEYMODULE_TYPE_METHOD_VERSION,
        CountminType_RdbLoad,
        CountminType_RdbSave,
        CountminType_AofRewrite,
        CountminType_MemUsage,
        NULL,  // digest
        CountminType_Free,
        NULL, NULL, 0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
    };
    // Data type names must be exactly 9 characters (Valkey requirement).
    CountminType = ValkeyModule_CreateDataType(ctx, "sketchcms", 1, &tm);
    if (CountminType == NULL) return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}

int CountminCommands_Register(ValkeyModuleCtx *ctx) {
    if (ValkeyModule_CreateCommand(ctx, "sketch.cms.create",
            Command_CountminCreate, "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.cms.add",
            Command_CountminAdd, "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.cms.est",
            Command_CountminEst, "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.cms.merge",
            Command_CountminMerge, "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.cms.info",
            Command_CountminInfo, "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.cms.getraw",
            Command_CountminGetraw, "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.cms.setraw",
            Command_CountminSetraw, "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}
