#include "itemsketch/itemsketch.h"

#include <cstdint>
#include <new>
#include <string>
#include <vector>

#include "sketches/itemsketch_sketch.h"

using datasketches::ItemSketchSketch;

struct ItemsketchObject {
    ItemSketchSketch sketch;
    ItemsketchObject() : sketch() {}
    explicit ItemsketchObject(uint32_t max_map_size) : sketch(max_map_size) {}
};

static ValkeyModuleType *ItemsketchType = NULL;

// --------------------------------------------------------------------------
// DataType callbacks
// --------------------------------------------------------------------------

static void ItemsketchType_Free(void *value) {
    delete static_cast<ItemsketchObject *>(value);
}

static void ItemsketchType_RdbSave(ValkeyModuleIO *rdb, void *value) {
    ItemsketchObject *obj = static_cast<ItemsketchObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_SaveUnsigned(rdb, 1);
    ValkeyModule_SaveStringBuffer(rdb,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

static void *ItemsketchType_RdbLoad(ValkeyModuleIO *rdb, int encver) {
    (void)encver;
    uint64_t mod_version = ValkeyModule_LoadUnsigned(rdb);
    if (mod_version != 1) return NULL;

    size_t len;
    char *buf = ValkeyModule_LoadStringBuffer(rdb, &len);
    if (!buf) return NULL;

    ItemsketchObject *obj = new(std::nothrow) ItemsketchObject();
    if (!obj) {
        ValkeyModule_Free(buf);
        return NULL;
    }
    try {
        obj->sketch = ItemSketchSketch::deserialize(
            reinterpret_cast<const uint8_t *>(buf), len);
    } catch (...) {
        delete obj;
        ValkeyModule_Free(buf);
        return NULL;
    }
    ValkeyModule_Free(buf);
    return obj;
}

static void ItemsketchType_AofRewrite(ValkeyModuleIO *aof, ValkeyModuleString *key,
                                       void *value) {
    ItemsketchObject *obj = static_cast<ItemsketchObject *>(value);
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_EmitAOF(aof, "SKETCH.ITEMSKETCH.SETRAW", "sb",
                         key,
                         reinterpret_cast<const char *>(bytes.data()),
                         static_cast<size_t>(bytes.size()));
}

static size_t ItemsketchType_MemUsage(const void *value) {
    const ItemsketchObject *obj = static_cast<const ItemsketchObject *>(value);
    return sizeof(ItemsketchObject) + obj->sketch.get_serialized_size_bytes();
}

// --------------------------------------------------------------------------
// Command: SKETCH.ITEMSKETCH.CREATE key [maxMapSize]
// --------------------------------------------------------------------------

static int Command_ItemsketchCreate(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                    int argc) {
    if (argc < 2 || argc > 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY) {
        if (ValkeyModule_ModuleTypeGetType(key) != ItemsketchType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }
        return ValkeyModule_ReplyWithError(ctx, "ERR key already exists");
    }

    uint32_t max_map_size = ItemSketchSketch::DEFAULT_MAX_MAP_SIZE;
    if (argc == 3) {
        long long val;
        if (ValkeyModule_StringToLongLong(argv[2], &val) != VALKEYMODULE_OK ||
            val < static_cast<long long>(ItemSketchSketch::MIN_MAX_MAP_SIZE) ||
            val > static_cast<long long>(ItemSketchSketch::MAX_MAX_MAP_SIZE)) {
            return ValkeyModule_ReplyWithError(ctx,
                "ERR maxMapSize must be between 8 and 65536");
        }
        max_map_size = static_cast<uint32_t>(val);
    }

    ItemsketchObject *obj = new(std::nothrow) ItemsketchObject(max_map_size);
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    ValkeyModule_ModuleTypeSetValue(key, ItemsketchType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.ITEMSKETCH.ADD key item [item ...]
// --------------------------------------------------------------------------

static int Command_ItemsketchAdd(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                 int argc) {
    if (argc < 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != ItemsketchType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    ItemsketchObject *obj;
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        obj = new(std::nothrow) ItemsketchObject(ItemSketchSketch::DEFAULT_MAX_MAP_SIZE);
        if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
        ValkeyModule_ModuleTypeSetValue(key, ItemsketchType, obj);
    } else {
        obj = static_cast<ItemsketchObject *>(ValkeyModule_ModuleTypeGetValue(key));
    }

    for (int i = 2; i < argc; i++) {
        size_t item_len;
        const char *item_str = ValkeyModule_StringPtrLen(argv[i], &item_len);
        obj->sketch.update(std::string(item_str, item_len));
    }

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithLongLong(ctx, 1);
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.ITEMSKETCH.MERGE dest src [src ...]
// --------------------------------------------------------------------------

static int Command_ItemsketchMerge(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                   int argc) {
    if (argc < 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *dest_key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int dest_type = ValkeyModule_KeyType(dest_key);
    if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(dest_key) != ItemsketchType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    ItemsketchObject *dest_obj;
    if (dest_type == VALKEYMODULE_KEYTYPE_EMPTY) {
        dest_obj = new(std::nothrow) ItemsketchObject(ItemSketchSketch::DEFAULT_MAX_MAP_SIZE);
        if (!dest_obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
        ValkeyModule_ModuleTypeSetValue(dest_key, ItemsketchType, dest_obj);
    } else {
        dest_obj = static_cast<ItemsketchObject *>(
            ValkeyModule_ModuleTypeGetValue(dest_key));
    }

    for (int i = 2; i < argc; i++) {
        ValkeyModuleKey *src_key = static_cast<ValkeyModuleKey *>(
            ValkeyModule_OpenKey(ctx, argv[i], VALKEYMODULE_READ));

        int src_type = ValkeyModule_KeyType(src_key);
        if (src_type == VALKEYMODULE_KEYTYPE_EMPTY) continue;
        if (ValkeyModule_ModuleTypeGetType(src_key) != ItemsketchType) {
            return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
        }

        ItemsketchObject *src_obj = static_cast<ItemsketchObject *>(
            ValkeyModule_ModuleTypeGetValue(src_key));
        dest_obj->sketch.merge(src_obj->sketch);
    }

    std::vector<uint8_t> bytes = dest_obj->sketch.serialize();
    ValkeyModule_Replicate(ctx, "SKETCH.ITEMSKETCH.SETRAW", "sb",
                           argv[1],
                           reinterpret_cast<const char *>(bytes.data()),
                           static_cast<size_t>(bytes.size()));

    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.ITEMSKETCH.TOPK key k
// --------------------------------------------------------------------------

static int Command_ItemsketchTopk(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
    if (ValkeyModule_ModuleTypeGetType(key) != ItemsketchType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    long long k;
    if (ValkeyModule_StringToLongLong(argv[2], &k) != VALKEYMODULE_OK || k < 1) {
        return ValkeyModule_ReplyWithError(ctx, "ERR k must be a positive integer");
    }

    ItemsketchObject *obj = static_cast<ItemsketchObject *>(
        ValkeyModule_ModuleTypeGetValue(key));
    auto results = obj->sketch.get_top_k(static_cast<uint32_t>(k));

    // Return flat array: [item1, est1, lb1, ub1, item2, est2, lb2, ub2, ...]
    ValkeyModule_ReplyWithArray(ctx, results.size() * 4);
    for (const auto& fe : results) {
        ValkeyModule_ReplyWithStringBuffer(ctx, fe.item.data(), fe.item.size());
        ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(fe.estimate));
        ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(fe.lower_bound));
        ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(fe.upper_bound));
    }
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.ITEMSKETCH.FREQ key item
// --------------------------------------------------------------------------

static int Command_ItemsketchFreq(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
    if (ValkeyModule_ModuleTypeGetType(key) != ItemsketchType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    size_t item_len;
    const char *item_str = ValkeyModule_StringPtrLen(argv[2], &item_len);

    ItemsketchObject *obj = static_cast<ItemsketchObject *>(
        ValkeyModule_ModuleTypeGetValue(key));
    auto fe = obj->sketch.get_freq(std::string(item_str, item_len));

    ValkeyModule_ReplyWithArray(ctx, 3);
    ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(fe.estimate));
    ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(fe.lower_bound));
    ValkeyModule_ReplyWithLongLong(ctx, static_cast<long long>(fe.upper_bound));
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.ITEMSKETCH.GETRAW key
// --------------------------------------------------------------------------

static int Command_ItemsketchGetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
    if (ValkeyModule_ModuleTypeGetType(key) != ItemsketchType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    ItemsketchObject *obj = static_cast<ItemsketchObject *>(
        ValkeyModule_ModuleTypeGetValue(key));
    std::vector<uint8_t> bytes = obj->sketch.serialize();
    ValkeyModule_ReplyWithStringBuffer(ctx,
        reinterpret_cast<const char *>(bytes.data()), bytes.size());
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.ITEMSKETCH.SETRAW key data
// --------------------------------------------------------------------------

static int Command_ItemsketchSetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                    int argc) {
    if (argc != 3) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

    int type = ValkeyModule_KeyType(key);
    if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
        ValkeyModule_ModuleTypeGetType(key) != ItemsketchType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    size_t data_len;
    const char *data = ValkeyModule_StringPtrLen(argv[2], &data_len);

    ItemsketchObject *obj = new(std::nothrow) ItemsketchObject();
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    try {
        obj->sketch = ItemSketchSketch::deserialize(
            reinterpret_cast<const uint8_t *>(data), data_len);
    } catch (...) {
        delete obj;
        return ValkeyModule_ReplyWithError(ctx,
            "ERR invalid itemsketch data");
    }
    ValkeyModule_ModuleTypeSetValue(key, ItemsketchType, obj);

    ValkeyModule_ReplicateVerbatim(ctx);
    ValkeyModule_ReplyWithSimpleString(ctx, "OK");
    return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.ITEMSKETCH.INFO key
// --------------------------------------------------------------------------

static int Command_ItemsketchInfo(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                                  int argc) {
    if (argc != 2) return ValkeyModule_WrongArity(ctx);

    ValkeyModule_AutoMemory(ctx);

    ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

    int type = ValkeyModule_KeyType(key);
    if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
        return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
    }
    if (ValkeyModule_ModuleTypeGetType(key) != ItemsketchType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }

    ItemsketchObject *obj = static_cast<ItemsketchObject *>(
        ValkeyModule_ModuleTypeGetValue(key));

    ValkeyModule_ReplyWithArray(ctx, 12);

    ValkeyModule_ReplyWithSimpleString(ctx, "algorithm");
    ValkeyModule_ReplyWithSimpleString(ctx, "itemsketch");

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

int ItemsketchType_Register(ValkeyModuleCtx *ctx) {
    ValkeyModuleTypeMethods tm = {
        VALKEYMODULE_TYPE_METHOD_VERSION,
        ItemsketchType_RdbLoad,
        ItemsketchType_RdbSave,
        ItemsketchType_AofRewrite,
        ItemsketchType_MemUsage,
        NULL,  // digest
        ItemsketchType_Free,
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
    ItemsketchType = ValkeyModule_CreateDataType(ctx, "sketchitm", 1, &tm);
    if (ItemsketchType == NULL) return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}

int ItemsketchCommands_Register(ValkeyModuleCtx *ctx) {
    if (ValkeyModule_CreateCommand(ctx, "sketch.itemsketch.create",
            Command_ItemsketchCreate, "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.itemsketch.add",
            Command_ItemsketchAdd, "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.itemsketch.merge",
            Command_ItemsketchMerge, "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.itemsketch.topk",
            Command_ItemsketchTopk, "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.itemsketch.freq",
            Command_ItemsketchFreq, "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.itemsketch.getraw",
            Command_ItemsketchGetraw, "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.itemsketch.setraw",
            Command_ItemsketchSetraw, "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    if (ValkeyModule_CreateCommand(ctx, "sketch.itemsketch.info",
            Command_ItemsketchInfo, "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
        return VALKEYMODULE_ERR;
    return VALKEYMODULE_OK;
}
