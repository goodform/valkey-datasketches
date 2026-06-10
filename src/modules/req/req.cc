#include "req/req.h"

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <new>
#include <vector>

#include "sketches/req_sketch.h"
#include "sketches/req_union.h"

using datasketches::ReqSketch;
using datasketches::ReqUnion;

struct ReqObject {
  ReqSketch sketch;
  ReqObject() : sketch() {}
  explicit ReqObject(uint16_t k) : sketch(k) {}
};

static ValkeyModuleType *ReqType = NULL;

// --------------------------------------------------------------------------
// DataType callbacks
// --------------------------------------------------------------------------

static void ReqType_Free(void *value) {
  delete static_cast<ReqObject *>(value);
}

static void ReqType_RdbSave(ValkeyModuleIO *rdb, void *value) {
  ReqObject *obj = static_cast<ReqObject *>(value);
  std::vector<uint8_t> bytes = obj->sketch.serialize();
  ValkeyModule_SaveUnsigned(rdb, 1);
  ValkeyModule_SaveStringBuffer(rdb,
      reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

static void *ReqType_RdbLoad(ValkeyModuleIO *rdb, int encver) {
  (void)encver;
  uint64_t mod_version = ValkeyModule_LoadUnsigned(rdb);
  if (mod_version != 1) return NULL;

  size_t len;
  char *buf = ValkeyModule_LoadStringBuffer(rdb, &len);
  if (!buf) return NULL;

  ReqObject *obj = new(std::nothrow) ReqObject();
  if (!obj) {
    ValkeyModule_Free(buf);
    return NULL;
  }

  try {
    obj->sketch = ReqSketch::deserialize(
        reinterpret_cast<const uint8_t *>(buf), len);
  } catch (...) {
    delete obj;
    ValkeyModule_Free(buf);
    return NULL;
  }

  ValkeyModule_Free(buf);
  return obj;
}

static void ReqType_AofRewrite(ValkeyModuleIO *aof, ValkeyModuleString *key,
                               void *value) {
  ReqObject *obj = static_cast<ReqObject *>(value);
  std::vector<uint8_t> bytes = obj->sketch.serialize();
  ValkeyModule_EmitAOF(aof, "SKETCH.REQ.SETRAW", "sb",
                       key,
                       reinterpret_cast<const char *>(bytes.data()),
                       static_cast<size_t>(bytes.size()));
}

static size_t ReqType_MemUsage(const void *value) {
  const ReqObject *obj = static_cast<const ReqObject *>(value);
  return sizeof(ReqObject) + obj->sketch.get_serialized_size_bytes();
}

// --------------------------------------------------------------------------
// Command: SKETCH.REQ.CREATE key [k]
// --------------------------------------------------------------------------

static int Command_ReqCreate(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                             int argc) {
  if (argc < 2 || argc > 3) return ValkeyModule_WrongArity(ctx);

  ValkeyModule_AutoMemory(ctx);

  ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
      ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

  int type = ValkeyModule_KeyType(key);
  if (type != VALKEYMODULE_KEYTYPE_EMPTY) {
    if (ValkeyModule_ModuleTypeGetType(key) != ReqType) {
      return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }
    return ValkeyModule_ReplyWithError(ctx, "ERR key already exists");
  }

  uint16_t k = ReqSketch::DEFAULT_K;
  if (argc == 3) {
    long long val;
    if (ValkeyModule_StringToLongLong(argv[2], &val) != VALKEYMODULE_OK ||
        val < ReqSketch::MIN_K || val > ReqSketch::MAX_K) {
      return ValkeyModule_ReplyWithError(ctx, "ERR k must be between 4 and 1024");
    }
    k = static_cast<uint16_t>(val);
  }

  ReqObject *obj = new(std::nothrow) ReqObject(k);
  if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
  ValkeyModule_ModuleTypeSetValue(key, ReqType, obj);

  ValkeyModule_ReplicateVerbatim(ctx);
  ValkeyModule_ReplyWithSimpleString(ctx, "OK");
  return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.REQ.ADD key value [value ...]
// --------------------------------------------------------------------------

static int Command_ReqAdd(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                          int argc) {
  if (argc < 3) return ValkeyModule_WrongArity(ctx);

  ValkeyModule_AutoMemory(ctx);

  ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
      ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

  int type = ValkeyModule_KeyType(key);
  if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
      ValkeyModule_ModuleTypeGetType(key) != ReqType) {
    return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
  }

  ReqObject *obj;
  if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
    obj = new(std::nothrow) ReqObject(ReqSketch::DEFAULT_K);
    if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
    ValkeyModule_ModuleTypeSetValue(key, ReqType, obj);
  } else {
    obj = static_cast<ReqObject *>(ValkeyModule_ModuleTypeGetValue(key));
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
// Command: SKETCH.REQ.MERGE destkey numkeys key [key ...]
// --------------------------------------------------------------------------

static int Command_ReqMerge(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
      ValkeyModule_ModuleTypeGetType(dest_key) != ReqType) {
    return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
  }

  uint16_t k = ReqSketch::DEFAULT_K;

  if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY) {
    ReqObject *dest_obj = static_cast<ReqObject *>(
        ValkeyModule_ModuleTypeGetValue(dest_key));
    k = dest_obj->sketch.get_k();
  } else {
    for (int i = 3; i < argc; i++) {
      ValkeyModuleKey *src = static_cast<ValkeyModuleKey *>(
          ValkeyModule_OpenKey(ctx, argv[i], VALKEYMODULE_READ));
      if (ValkeyModule_KeyType(src) == VALKEYMODULE_KEYTYPE_EMPTY) continue;
      if (ValkeyModule_ModuleTypeGetType(src) != ReqType) {
        return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
      }
      ReqObject *obj = static_cast<ReqObject *>(
          ValkeyModule_ModuleTypeGetValue(src));
      k = obj->sketch.get_k();
      break;
    }
  }

  ReqUnion u(k);

  if (dest_type != VALKEYMODULE_KEYTYPE_EMPTY) {
    ReqObject *dest_obj = static_cast<ReqObject *>(
        ValkeyModule_ModuleTypeGetValue(dest_key));
    u.update(dest_obj->sketch);
  }

  for (int i = 3; i < argc; i++) {
    ValkeyModuleKey *src = static_cast<ValkeyModuleKey *>(
        ValkeyModule_OpenKey(ctx, argv[i], VALKEYMODULE_READ));
    int src_type = ValkeyModule_KeyType(src);
    if (src_type == VALKEYMODULE_KEYTYPE_EMPTY) continue;
    if (ValkeyModule_ModuleTypeGetType(src) != ReqType) {
      return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
    }
    ReqObject *obj = static_cast<ReqObject *>(
        ValkeyModule_ModuleTypeGetValue(src));
    u.update(obj->sketch);
  }

  ReqSketch result = u.get_result();
  ReqObject *new_obj = new(std::nothrow) ReqObject(k);
  if (!new_obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");
  new_obj->sketch = result;
  ValkeyModule_ModuleTypeSetValue(dest_key, ReqType, new_obj);

  ValkeyModule_ReplicateVerbatim(ctx);
  ValkeyModule_ReplyWithSimpleString(ctx, "OK");
  return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.REQ.QUANTILE key rank [rank ...]
// --------------------------------------------------------------------------

static int Command_ReqQuantile(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                               int argc) {
  if (argc < 3) return ValkeyModule_WrongArity(ctx);

  ValkeyModule_AutoMemory(ctx);

  ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
      ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

  int type = ValkeyModule_KeyType(key);
  if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
    return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
  }
  if (ValkeyModule_ModuleTypeGetType(key) != ReqType) {
    return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
  }

  ReqObject *obj = static_cast<ReqObject *>(ValkeyModule_ModuleTypeGetValue(key));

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
// Command: SKETCH.REQ.RANK key value [value ...]
// --------------------------------------------------------------------------

static int Command_ReqRank(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                           int argc) {
  if (argc < 3) return ValkeyModule_WrongArity(ctx);

  ValkeyModule_AutoMemory(ctx);

  ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
      ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

  int type = ValkeyModule_KeyType(key);
  if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
    return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
  }
  if (ValkeyModule_ModuleTypeGetType(key) != ReqType) {
    return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
  }

  ReqObject *obj = static_cast<ReqObject *>(ValkeyModule_ModuleTypeGetValue(key));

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
// Command: SKETCH.REQ.GETRAW key
// --------------------------------------------------------------------------

static int Command_ReqGetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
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
  if (ValkeyModule_ModuleTypeGetType(key) != ReqType) {
    return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
  }

  ReqObject *obj = static_cast<ReqObject *>(ValkeyModule_ModuleTypeGetValue(key));
  std::vector<uint8_t> bytes = obj->sketch.serialize();
  ValkeyModule_ReplyWithStringBuffer(ctx,
      reinterpret_cast<const char *>(bytes.data()), bytes.size());
  return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.REQ.SETRAW key blob
// --------------------------------------------------------------------------

static int Command_ReqSetraw(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                             int argc) {
  if (argc != 3) return ValkeyModule_WrongArity(ctx);

  ValkeyModule_AutoMemory(ctx);

  ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
      ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ | VALKEYMODULE_WRITE));

  int type = ValkeyModule_KeyType(key);
  if (type != VALKEYMODULE_KEYTYPE_EMPTY &&
      ValkeyModule_ModuleTypeGetType(key) != ReqType) {
    return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
  }

  size_t data_len;
  const char *data = ValkeyModule_StringPtrLen(argv[2], &data_len);

  ReqObject *obj = new(std::nothrow) ReqObject();
  if (!obj) return ValkeyModule_ReplyWithError(ctx, "ERR out of memory");

  try {
    obj->sketch = ReqSketch::deserialize(
        reinterpret_cast<const uint8_t *>(data), data_len);
  } catch (...) {
    delete obj;
    return ValkeyModule_ReplyWithError(ctx, "ERR invalid REQ sketch data");
  }

  ValkeyModule_ModuleTypeSetValue(key, ReqType, obj);

  ValkeyModule_ReplicateVerbatim(ctx);
  ValkeyModule_ReplyWithSimpleString(ctx, "OK");
  return VALKEYMODULE_OK;
}

// --------------------------------------------------------------------------
// Command: SKETCH.REQ.INFO key
// --------------------------------------------------------------------------

static int Command_ReqInfo(ValkeyModuleCtx *ctx, ValkeyModuleString **argv,
                           int argc) {
  if (argc != 2) return ValkeyModule_WrongArity(ctx);

  ValkeyModule_AutoMemory(ctx);

  ValkeyModuleKey *key = static_cast<ValkeyModuleKey *>(
      ValkeyModule_OpenKey(ctx, argv[1], VALKEYMODULE_READ));

  int type = ValkeyModule_KeyType(key);
  if (type == VALKEYMODULE_KEYTYPE_EMPTY) {
    return ValkeyModule_ReplyWithError(ctx, "ERR no such key");
  }
  if (ValkeyModule_ModuleTypeGetType(key) != ReqType) {
    return ValkeyModule_ReplyWithError(ctx, VALKEYMODULE_ERRORMSG_WRONGTYPE);
  }

  ReqObject *obj = static_cast<ReqObject *>(ValkeyModule_ModuleTypeGetValue(key));

  ValkeyModule_ReplyWithArray(ctx, 10);

  ValkeyModule_ReplyWithSimpleString(ctx, "algorithm");
  ValkeyModule_ReplyWithSimpleString(ctx, "req");

  ValkeyModule_ReplyWithSimpleString(ctx, "k");
  ValkeyModule_ReplyWithLongLong(ctx, obj->sketch.get_k());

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

int ReqType_Register(ValkeyModuleCtx *ctx) {
  ValkeyModuleTypeMethods tm = {
      VALKEYMODULE_TYPE_METHOD_VERSION,
      ReqType_RdbLoad,
      ReqType_RdbSave,
      ReqType_AofRewrite,
      ReqType_MemUsage,
      NULL,  // digest
      ReqType_Free,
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

  ReqType = ValkeyModule_CreateDataType(ctx, "sketchreq", 1, &tm);
  if (ReqType == NULL) return VALKEYMODULE_ERR;
  return VALKEYMODULE_OK;
}

int ReqCommands_Register(ValkeyModuleCtx *ctx) {
  if (ValkeyModule_CreateCommand(ctx, "sketch.req.create", Command_ReqCreate,
                                 "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
    return VALKEYMODULE_ERR;
  if (ValkeyModule_CreateCommand(ctx, "sketch.req.add", Command_ReqAdd,
                                 "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
    return VALKEYMODULE_ERR;
  if (ValkeyModule_CreateCommand(ctx, "sketch.req.merge", Command_ReqMerge,
                                 "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
    return VALKEYMODULE_ERR;
  if (ValkeyModule_CreateCommand(ctx, "sketch.req.quantile", Command_ReqQuantile,
                                 "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
    return VALKEYMODULE_ERR;
  if (ValkeyModule_CreateCommand(ctx, "sketch.req.rank", Command_ReqRank,
                                 "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
    return VALKEYMODULE_ERR;
  if (ValkeyModule_CreateCommand(ctx, "sketch.req.getraw", Command_ReqGetraw,
                                 "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
    return VALKEYMODULE_ERR;
  if (ValkeyModule_CreateCommand(ctx, "sketch.req.setraw", Command_ReqSetraw,
                                 "write deny-oom", 1, 1, 1) == VALKEYMODULE_ERR)
    return VALKEYMODULE_ERR;
  if (ValkeyModule_CreateCommand(ctx, "sketch.req.info", Command_ReqInfo,
                                 "readonly", 1, 1, 1) == VALKEYMODULE_ERR)
    return VALKEYMODULE_ERR;
  return VALKEYMODULE_OK;
}
