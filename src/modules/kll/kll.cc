#include "kll/kll.h"

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <new>
#include <vector>

#include "sketches/kll_sketch.h"
#include "sketches/kll_union.h"

using datasketches::KllSketch;
using datasketches::KllUnion;

struct KllObject {
  KllSketch sketch;
  KllObject() : sketch() {}
  explicit KllObject(uint8_t lg_k) : sketch(lg_k) {}
};

static ValkeyModuleType *KllType = NULL;

// --------------------------------------------------------------------------
// DataType callbacks
// --------------------------------------------------------------------------

static void KllType_Free(void *value) {
  delete static_cast<KllObject *>(value);
}

static void KllType_RdbSave(ValkeyModuleIO *rdb, void *value) {
  KllObject *obj = static_cast<KllObject *>(value);
  std::vector<uint8_t> bytes = obj->sketch.serialize();
  ValkeyModule_SaveUnsigned(rdb, 1);
  ValkeyModule_SaveStringBuffer(rdb,
      reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

static void *KllType_RdbLoad(ValkeyModuleIO *rdb, int encver) {
  (void)encver;
  uint64_t mod_version = ValkeyModule_LoadUnsigned(rdb);
  if (mod_version != 1) return NULL;

  size_t len;
  char *buf = ValkeyModule_LoadStringBuffer(rdb, &len);
  if (!buf) return NULL;

  KllObject *obj = new(std::nothrow) KllObject();
  if (!obj) {
    ValkeyModule_Free(buf);
    return NULL;
  }

  try {
    obj->sketch = KllSketch::deserialize(
        reinterpret_cast<const uint8_t *>(buf), len);
  } catch (...) {
    delete obj;
    ValkeyModule_Free(buf);
    return NULL;
  }

  ValkeyModule_Free(buf);
  return obj;
}

static void KllType_AofRewrite(ValkeyModuleIO *aof, ValkeyModuleString *key,
                               void *value) {
  KllObject *obj = static_cast<KllObject *>(value);
  std::vector<uint8_t> bytes = obj->sketch.serialize();
  ValkeyModule_EmitAOF(aof, "SKETCH.KLL.SETRAW", "sb",
                       key,
                       reinterpret_cast<const char *>(bytes.data()),
                       static_cast<size_t>(bytes.size()));
}

static size_t KllType_MemUsage(const void *value) {
  const KllObject *obj = static_cast<const KllObject *>(value);
  return sizeof(KllObject) + obj->sketch.get_serialized_size_bytes();
}

// --------------------------------------------------------------------------
// Command: SKETCH.KLL.CREATE key [lgK]
// --------------------------------------------------------------------------

static int Command_KllCreate(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                             int argc) {
  if (argc < 2 || argc > 3) return ValkeyModule_WrongArity(ctx);

  ValkeyModule_AutoMemory(ctx);

  ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
      ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

  int type = ValkeyModule_KeyType(key);
  if (type != VALKEYMODULE_KEYTYPE_EMPTY) {
    if (ValkeyModule_ModuleTypeGetType(key) != KllType) {
      return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }
    return ValkeyModule_ReplyWithError(ctx, "ERR key already exists");
  }

  uint8_t lg_k = KllSketch::DEFAULT_LG_K;
  if (argc == 3) {
    long long val;
    if (ValkeyModule_StringToLongLong(argv[2], &val) != VALKEYMODULE_OK ||
        val < KllSketch::MIN_LG_K || val > KllSketch::MAX_LG_K) {
      return ValkeyModule_ReplyWithError(ctx, "ERR lgK must be between 4 and 16");
    }
    lg_k = static_cast<uint8_t>(val);
  }

  KllObject *obj = new(std::nothrow) KllObject(lg_k);
  if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
  ValkeyModule_ModuleTypeSetValue(key, KllType, obj);

  ValkeyModule_ReplicateVerbatim(ctx);
  ValkeyModule_ReplyWithSimpleString(ctx, "OK");
  return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.KLL.ADD key value [value ...]
// --------------------------------------------------------------------------

static int Command_KllAdd(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                          int argc) {
  if (argc < 3) return ValkeyModule_WrongArity(ctx);

  ValkeyModule_AutoMemory(ctx);

  ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
      ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

  int type = ValkeyModule_KeyType(key);
  if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
      ValkeyModule_ModuleTypeGetType(key) != KllType) {
    return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
  }

  KllObject *obj;
  if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
    obj = new(std::nothrow) KllObject(KllSketch::DEFAULT_LG_K);
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    ValkeyModule_ModuleTypeSetValue(key, KllType, obj);
  } else {
    obj = static_cast<KllObject *>(ValkeyModule_ModuleTypeGetValue(key));
  }

  for (int i = 2; i < argc; i++) {
    double val;
    if (ValkeyModule_StringToDouble(argv[i], &val) != VALKEYMODULE_OK) {
      return ValkeyModule_ReplyWithError(ctx, "ERR value is not a valid double");
    }
    obj->sketch.update(val);
  }

  ValkeyModule_ReplicateVerbatim(ctx);
  ValkeyModule_ReplyWithLongLong(ctx, 1);
  return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.KLL.MERGE destkey numkeys key [key ...]
// --------------------------------------------------------------------------

static int Command_KllMerge(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
      ValkeyModule_ModuleTypeGetType(dest_key) != KllType) {
    return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
  }

  uint8_t lg_k = KllSketch::DEFAULT_LG_K;

  if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY) {
    KllObject *dest_obj = static_cast<KllObject *>(
        ValkeyModule_ModuleTypeGetValue(dest_key));
    lg_k = dest_obj->sketch.get_lg_k();
  } else {
    for (int i = 3; i < argc; i++) {
      ValkeyModuleKey *src = static_cast<ValkeyModuleKey *>(
          ValkeyModule_OpenKey(ctx, argv[i], VALKEYMODULE_READ));
      if (ValkeyModule_KeyType(src) == VALKEYMODULE_KEYTYPE_EMPTY) continue;
      if (ValkeyModule_ModuleTypeGetType(src) != KllType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
      }
      KllObject *obj = static_cast<KllObject *>(
          ValkeyModule_ModuleTypeGetValue(src));
      lg_k = obj->sketch.get_lg_k();
      break;
    }
  }

  KllUnion kll_union(lg_k);

  if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY) {
    KllObject *dest_obj = static_cast<KllObject *>(
        ValkeyModule_ModuleTypeGetValue(dest_key));
    kll_union.update(dest_obj->sketch);
  }

  for (int i = 3; i < argc; i++) {
    ValkeyModuleKey *src = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[i], VALKEYMODULE_READ));
    int src_type = ValkeyModule_KeyType(src);
    if (src_type == VALKEYMODULE_KEYTYPE_EMPTY) continue;
    if (ValkeyModule_ModuleTypeGetType(src) != KllType) {
      return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }
    KllObject *obj = static_cast<KllObject *>(
        ValkeyModule_ModuleTypeGetValue(src));
    kll_union.update(obj->sketch);
  }

  KllSketch result = kll_union.get_result();
  KllObject *new_obj = new(std::nothrow) KllObject(lg_k);
  if (!new_obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
  new_obj->sketch = result;
  ValkeyModule_ModuleTypeSetValue(dest_key, KllType, new_obj);

  ValkeyModule_ReplicateVerbatim(ctx);
  ValkeyModule_ReplyWithSimpleString(ctx, "OK");
  return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.KLL.QUANTILE key rank [rank ...]
// --------------------------------------------------------------------------

static int Command_KllQuantile(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                               int argc) {
  if (argc < 3) return ValkeyModule_WrongArity(ctx);

  ValkeyModule_AutoMemory(ctx);

  ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
      ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

  int type = ValkeyModule_KeyType(key);
  if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
    return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
  }
  if (ValkeyModule_ModuleTypeGetType(key) != KllType) {
    return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
  }

  KllObject *obj = static_cast<KllObject *>(ValkeyModule_ModuleTypeGetValue(key));

  std::vector<double> ranks;
  ranks.reserve(argc - 2);
  for (int i = 2; i < argc; i++) {
    double rank;
    if (ValkeyModule_StringToDouble(argv[i], &rank) != VALKEYMODULE_OK ||
        rank < 0.0 || rank > 1.0) {
      return ValkeyModule_ReplyWithError(ctx, "ERR rank must be between 0 and 1");
    }
    ranks.push_back(rank);
  }

  ValkeyModule_ReplyWithArray(ctx, argc - 2);
  for (size_t i = 0; i < ranks.size(); i++) {
    ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_quantile(ranks[i]));
  }

  return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.KLL.RANK key value [value ...]
// --------------------------------------------------------------------------

static int Command_KllRank(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                           int argc) {
  if (argc < 3) return ValkeyModule_WrongArity(ctx);

  ValkeyModule_AutoMemory(ctx);

  ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
      ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

  int type = ValkeyModule_KeyType(key);
  if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
    return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
  }
  if (ValkeyModule_ModuleTypeGetType(key) != KllType) {
    return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
  }

  KllObject *obj = static_cast<KllObject *>(ValkeyModule_ModuleTypeGetValue(key));

  std::vector<double> values;
  values.reserve(argc - 2);
  for (int i = 2; i < argc; i++) {
    double val;
    if (ValkeyModule_StringToDouble(argv[i], &val) != VALKEYMODULE_OK) {
      return ValkeyModule_ReplyWithError(ctx, "ERR value is not a valid double");
    }
    values.push_back(val);
  }

  ValkeyModule_ReplyWithArray(ctx, argc - 2);
  for (size_t i = 0; i < values.size(); i++) {
    ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_rank(values[i]));
  }

  return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.KLL.GETRAW key
// --------------------------------------------------------------------------

static int Command_KllGetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
  if (ValkeyModule_ModuleTypeGetType(key) != KllType) {
    return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
  }

  KllObject *obj = static_cast<KllObject *>(ValkeyModule_ModuleTypeGetValue(key));
  std::vector<uint8_t> bytes = obj->sketch.serialize();
  ValkeyModule_ReplyWithStringBuffer(ctx,
      reinterpret_cast<const char *>(bytes.data()), bytes.size());
  return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.KLL.SETRAW key blob
// --------------------------------------------------------------------------

static int Command_KllSetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                             int argc) {
  if (argc != 3) return ValkeyModule_WrongArity(ctx);

  ValkeyModule_AutoMemory(ctx);

  ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
      ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

  int type = ValkeyModule_KeyType(key);
  if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
      ValkeyModule_ModuleTypeGetType(key) != KllType) {
    return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
  }

  size_t data_len;
  const char *data = ValkeyModule_StringPtrLen(argv[2], &data_len);

  KllObject *obj = new(std::nothrow) KllObject();
  if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");

  try {
    obj->sketch = KllSketch::deserialize(
        reinterpret_cast<const uint8_t *>(data), data_len);
  } catch (...) {
    delete obj;
    return ValkeyModule_ReplyWithError(ctx, "ERR invalid KLL sketch data");
  }

  ValkeyModule_ModuleTypeSetValue(key, KllType, obj);

  ValkeyModule_ReplicateVerbatim(ctx);
  ValkeyModule_ReplyWithSimpleString(ctx, "OK");
  return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.KLL.INFO key
// --------------------------------------------------------------------------

static int Command_KllInfo(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                           int argc) {
  if (argc != 2) return ValkeyModule_WrongArity(ctx);

  ValkeyModule_AutoMemory(ctx);

  ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
      ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

  int type = ValkeyModule_KeyType(key);
  if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
    return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
  }
  if (ValkeyModule_ModuleTypeGetType(key) != KllType) {
    return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
  }

  KllObject *obj = static_cast<KllObject *>(ValkeyModule_ModuleTypeGetValue(key));

  ValkeyModule_ReplyWithArray(ctx, 10);

  ValkeyModule_ReplyWithSimpleString(ctx, "algorithm");
  ValkeyModule_ReplyWithSimpleString(ctx, "kll");

  ValkeyModule_ReplyWithSimpleString(ctx, "lg_k");
  ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_lg_k());

  ValkeyModule_ReplyWithSimpleString(ctx, "n");
  ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_n());

  ValkeyModule_ReplyWithSimpleString(ctx, "min");
  ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_min_value());

  ValkeyModule_ReplyWithSimpleString(ctx, "max");
  ValkeyModule_ReplyWithDouble(ctx, obj->sketch.get_max_value());

  return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Registration
// --------------------------------------------------------------------------

int KllType_Register(ValkeyModuleCtx *ctx) {
  ValkeyModuleTypeMethods tm = {
      VALKEYMODULE_TYPE_METHOD_VERSION,
      KllType_RdbLoad,
      KllType_RdbSave,
      KllType_AofRewrite,
      KllType_MemUsage,
      NULL,  // digest
      KllType_Free,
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

  KllType = ValkeyModule_CreateDataType(ctx, "sketchkll", 1, &tm);
  if (KllType == NULL) return VALKEYMODULE_ERR;
  return VALKEYMODULE_OK;
}

int KllCommands_Register(ValkeyModuleCtx *ctx) {
  if (ValkeyModule_CreateCommand(ctx, "sketch.kll.create", Command_KllCreate,
                                 "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR) {
    return VALKEYMODULE_ERR;
  }

  if (ValkeyModule_CreateCommand(ctx, "sketch.kll.add", Command_KllAdd,
                                 "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR) {
    return VALKEYMODULE_ERR;
  }

  if (ValkeyModule_CreateCommand(ctx, "sketch.kll.merge", Command_KllMerge,
                                 "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR) {
    return VALKEYMODULE_ERR;
  }

  if (ValkeyModule_CreateCommand(ctx, "sketch.kll.quantile", Command_KllQuantile,
                                 "readonly", 1, 1, 1) == VALKEYMODULE_ERR) {
    return VALKEYMODULE_ERR;
  }

  if (ValkeyModule_CreateCommand(ctx, "sketch.kll.rank", Command_KllRank,
                                 "readonly", 1, 1, 1) == VALKEYMODULE_ERR) {
    return VALKEYMODULE_ERR;
  }

  if (ValkeyModule_CreateCommand(ctx, "sketch.kll.getraw", Command_KllGetraw,
                                 "readonly", 1, 1, 1) == VALKEYMODULE_ERR) {
    return VALKEYMODULE_ERR;
  }

  if (ValkeyModule_CreateCommand(ctx, "sketch.kll.setraw", Command_KllSetraw,
                                 "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR) {
    return VALKEYMODULE_ERR;
  }

  if (ValkeyModule_CreateCommand(ctx, "sketch.kll.info", Command_KllInfo,
                                 "readonly", 1, 1, 1) == VALKEYMODULE_ERR) {
    return VALKEYMODULE_ERR;
  }

  return VALKEYMODULE_OK;
}
