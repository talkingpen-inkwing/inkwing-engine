#include <node_api.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "s9ke.h"

typedef struct {
  napi_env env;
  napi_ref read_hook;
  napi_ref write_hook;
  int closed;
  int hook_failed;
} node_cpu;

typedef struct {
  uint8_t *data;
  size_t length;
  int present;
} byte_view;

static pthread_mutex_t cpu_lock = PTHREAD_MUTEX_INITIALIZER;
static node_cpu *active_cpu;

static napi_value throw_napi(napi_env env, napi_status status, const char *call) {
  const napi_extended_error_info *info = NULL;
  const char *message = call;
  if (status == napi_pending_exception) return NULL;
  if (napi_get_last_error_info(env, &info) == napi_ok && info && info->error_message)
    message = info->error_message;
  napi_throw_error(env, NULL, message);
  return NULL;
}

#define NAPI_OR_RETURN(env, call) do { \
  napi_status status_ = (call); \
  if (status_ != napi_ok) return throw_napi((env), status_, #call); \
} while (0)

static int get_uint32(napi_env env, napi_value value, const char *name, uint32_t *out) {
  napi_valuetype type;
  double number;
  if (napi_typeof(env, value, &type) != napi_ok || type != napi_number ||
      napi_get_value_double(env, value, &number) != napi_ok ||
      !(number >= 0.0 && number <= 4294967295.0) ||
      (double)(uint32_t)number != number) {
    napi_throw_type_error(env, NULL, name);
    return 0;
  }
  *out = (uint32_t)number;
  return 1;
}

static int get_uint16(napi_env env, napi_value value, const char *name, uint16_t *out) {
  uint32_t number;
  if (!get_uint32(env, value, name, &number)) return 0;
  if (number > UINT16_MAX) {
    napi_throw_range_error(env, NULL, name);
    return 0;
  }
  *out = (uint16_t)number;
  return 1;
}

static int get_optional_uint32(napi_env env, napi_value object, const char *name,
                               uint32_t fallback, uint32_t *out) {
  bool has_property;
  napi_value value;
  napi_valuetype type;
  if (napi_has_named_property(env, object, name, &has_property) != napi_ok) return 0;
  if (!has_property) {
    *out = fallback;
    return 1;
  }
  if (napi_get_named_property(env, object, name, &value) != napi_ok ||
      napi_typeof(env, value, &type) != napi_ok) return 0;
  if (type == napi_undefined) {
    *out = fallback;
    return 1;
  }
  return get_uint32(env, value, name, out);
}

static int is_non_null_object(napi_env env, napi_value value) {
  napi_valuetype type;
  napi_value null_value;
  bool is_null;
  return napi_typeof(env, value, &type) == napi_ok && type == napi_object &&
         napi_get_null(env, &null_value) == napi_ok &&
         napi_strict_equals(env, value, null_value, &is_null) == napi_ok && !is_null;
}

static int get_byte_view(napi_env env, napi_value value, const char *name, byte_view *view) {
  bool is_typed_array;
  napi_typedarray_type type;
  size_t length;
  void *data;
  if (napi_is_typedarray(env, value, &is_typed_array) != napi_ok || !is_typed_array ||
      napi_get_typedarray_info(env, value, &type, &length, &data, NULL, NULL) != napi_ok ||
      type != napi_uint8_array) {
    napi_throw_type_error(env, NULL, name);
    return 0;
  }
  view->data = data;
  view->length = length;
  view->present = 1;
  return 1;
}

static int get_word_view(napi_env env, napi_value value, const char *name,
                         uint16_t **data, size_t *length) {
  bool is_typed_array;
  napi_typedarray_type type;
  void *raw;
  if (napi_is_typedarray(env, value, &is_typed_array) != napi_ok || !is_typed_array ||
      napi_get_typedarray_info(env, value, &type, length, &raw, NULL, NULL) != napi_ok ||
      type != napi_uint16_array) {
    napi_throw_type_error(env, NULL, name);
    return 0;
  }
  *data = raw;
  return 1;
}

static int read_image_properties(napi_env env, napi_value object, byte_view views[3]) {
  static const char *names[3] = {"spi", "romLow", "romHigh"};
  memset(views, 0, sizeof(byte_view) * 3);
  for (uint32_t kind = 0; kind < 3; kind++) {
    bool has_property;
    napi_value value;
    napi_valuetype type;
    if (napi_has_named_property(env, object, names[kind], &has_property) != napi_ok)
      return 0;
    if (!has_property) continue;
    if (napi_get_named_property(env, object, names[kind], &value) != napi_ok ||
        napi_typeof(env, value, &type) != napi_ok) return 0;
    if (type == napi_undefined) continue;
    if (!get_byte_view(env, value, names[kind], &views[kind])) return 0;
    if (views[kind].length > s9_blob_cap(kind) || (views[kind].length & 1u)) {
      napi_throw_range_error(env, NULL, "image length exceeds capacity or is not word-aligned");
      return 0;
    }
  }
  return 1;
}

static int commit_images(napi_env env, byte_view views[3]) {
  for (uint32_t kind = 0; kind < 3; kind++) {
    if (!views[kind].present) continue;
    if (views[kind].length)
      memcpy(s9_blob_ptr(kind), views[kind].data, views[kind].length);
    uint32_t committed = s9_blob_commit(kind, (uint32_t)views[kind].length);
    if (views[kind].length && committed != views[kind].length) {
      napi_throw_error(env, NULL, "native CPU rejected an image");
      return 0;
    }
  }
  return 1;
}

static int set_hook_reference(napi_env env, napi_value hooks, const char *name, napi_ref *out) {
  bool has_property;
  napi_value value;
  napi_valuetype type;
  if (napi_has_named_property(env, hooks, name, &has_property) != napi_ok) return 0;
  if (!has_property) return 1;
  if (napi_get_named_property(env, hooks, name, &value) != napi_ok ||
      napi_typeof(env, value, &type) != napi_ok) return 0;
  if (type == napi_undefined) return 1;
  if (type != napi_function) {
    napi_throw_type_error(env, NULL, "hook must be a function");
    return 0;
  }
  if (napi_create_reference(env, value, 1, out) != napi_ok) return 0;
  return 1;
}

static void delete_hooks(node_cpu *cpu) {
  if (cpu->read_hook) {
    napi_delete_reference(cpu->env, cpu->read_hook);
    cpu->read_hook = NULL;
  }
  if (cpu->write_hook) {
    napi_delete_reference(cpu->env, cpu->write_hook);
    cpu->write_hook = NULL;
  }
}

static int host_read(uint32_t space, uint32_t address, uint16_t *value) {
  node_cpu *cpu = active_cpu;
  napi_value callback, receiver, args[2], result;
  napi_valuetype type;
  double number;
  *value = space == S9_PROGRAM ? UINT16_MAX : 0;
  if (!cpu || cpu->closed || !cpu->read_hook) return 0;
  if (cpu->hook_failed) return 1;
  if (napi_get_reference_value(cpu->env, cpu->read_hook, &callback) != napi_ok ||
      napi_get_undefined(cpu->env, &receiver) != napi_ok ||
      napi_create_uint32(cpu->env, space, &args[0]) != napi_ok ||
      napi_create_uint32(cpu->env, address, &args[1]) != napi_ok ||
      napi_call_function(cpu->env, receiver, callback, 2, args, &result) != napi_ok) {
    cpu->hook_failed = 1;
    return 1;
  }
  if (napi_typeof(cpu->env, result, &type) != napi_ok) {
    cpu->hook_failed = 1;
    return 1;
  }
  if (type == napi_undefined) return 0;
  if (type != napi_number || napi_get_value_double(cpu->env, result, &number) != napi_ok ||
      !(number >= 0.0 && number <= 65535.0) || (double)(uint16_t)number != number) {
    napi_throw_type_error(cpu->env, NULL, "read hook must return uint16 or undefined");
    cpu->hook_failed = 1;
    return 1;
  }
  *value = (uint16_t)number;
  return 1;
}

static int host_write(uint32_t space, uint32_t address, uint16_t value) {
  node_cpu *cpu = active_cpu;
  napi_value callback, receiver, args[3], result;
  napi_valuetype type;
  bool handled;
  if (!cpu || cpu->closed || !cpu->write_hook) return 0;
  if (cpu->hook_failed) return 1;
  if (napi_get_reference_value(cpu->env, cpu->write_hook, &callback) != napi_ok ||
      napi_get_undefined(cpu->env, &receiver) != napi_ok ||
      napi_create_uint32(cpu->env, space, &args[0]) != napi_ok ||
      napi_create_uint32(cpu->env, address, &args[1]) != napi_ok ||
      napi_create_uint32(cpu->env, value, &args[2]) != napi_ok ||
      napi_call_function(cpu->env, receiver, callback, 3, args, &result) != napi_ok) {
    cpu->hook_failed = 1;
    return 1;
  }
  if (napi_typeof(cpu->env, result, &type) != napi_ok) {
    cpu->hook_failed = 1;
    return 1;
  }
  if (type == napi_undefined) return 0;
  if (type != napi_boolean || napi_get_value_bool(cpu->env, result, &handled) != napi_ok) {
    napi_throw_type_error(cpu->env, NULL, "write hook must return boolean or undefined");
    cpu->hook_failed = 1;
    return 1;
  }
  return handled ? 1 : 0;
}

static int lock_instance(napi_env env, napi_callback_info info, size_t argc,
                         napi_value *args, node_cpu **out) {
  napi_value self;
  node_cpu *cpu;
  size_t actual = argc;
  if (napi_get_cb_info(env, info, &actual, args, &self, NULL) != napi_ok) return 0;
  if (actual < argc) {
    napi_throw_type_error(env, NULL, "missing native CPU argument");
    return 0;
  }
  if (napi_unwrap(env, self, (void **)&cpu) != napi_ok || !cpu) return 0;
  if (pthread_mutex_trylock(&cpu_lock) != 0) {
    napi_throw_error(env, NULL, "native CPU is already executing");
    return 0;
  }
  if (cpu->closed || active_cpu != cpu) {
    pthread_mutex_unlock(&cpu_lock);
    napi_throw_error(env, NULL, "native CPU is closed");
    return 0;
  }
  cpu->hook_failed = 0;
  *out = cpu;
  return 1;
}

static napi_value finish_call(napi_env env, node_cpu *cpu, napi_value result) {
  bool pending = false;
  int hook_failed = cpu->hook_failed;
  cpu->hook_failed = 0;
  pthread_mutex_unlock(&cpu_lock);
  if (napi_is_exception_pending(env, &pending) != napi_ok || pending) return NULL;
  if (hook_failed) {
    napi_throw_error(env, NULL, "native CPU hook failed");
    return NULL;
  }
  return result;
}

static napi_value undefined_value(napi_env env) {
  napi_value value;
  if (napi_get_undefined(env, &value) != napi_ok) return NULL;
  return value;
}

static napi_value method_load_images(napi_env env, napi_callback_info info) {
  napi_value args[1], result;
  byte_view views[3];
  node_cpu *cpu;
  if (!lock_instance(env, info, 1, args, &cpu)) return NULL;
  if (!is_non_null_object(env, args[0])) {
    napi_throw_type_error(env, NULL, "images must be an object");
    return finish_call(env, cpu, NULL);
  }
  if (!read_image_properties(env, args[0], views) || !commit_images(env, views))
    return finish_call(env, cpu, NULL);
  result = undefined_value(env);
  return finish_call(env, cpu, result);
}

static napi_value method_load_pram(napi_env env, napi_callback_info info) {
  napi_value args[2], result;
  node_cpu *cpu;
  uint32_t start;
  uint16_t *words;
  size_t length;
  if (!lock_instance(env, info, 2, args, &cpu)) return NULL;
  if (!get_uint32(env, args[0], "startWord must be uint32", &start) ||
      !get_word_view(env, args[1], "words must be Uint16Array", &words, &length))
    return finish_call(env, cpu, NULL);
  if (length > UINT32_MAX || start > UINT32_MAX - (uint32_t)length) {
    napi_throw_range_error(env, NULL, "PRAM word range overflows uint32");
    return finish_call(env, cpu, NULL);
  }
  if (s9_get(S9_STATUS) != S9_OK) {
    napi_throw_error(env, NULL, "clear CPU status before loading PRAM");
    return finish_call(env, cpu, NULL);
  }
  for (size_t index = 0; index < length; index++) {
    s9_write(S9_PROGRAM, start + (uint32_t)index, words[index]);
    if (s9_get(S9_STATUS) != S9_OK) {
      napi_throw_range_error(env, NULL, "PRAM write was rejected");
      return finish_call(env, cpu, NULL);
    }
  }
  result = undefined_value(env);
  return finish_call(env, cpu, result);
}

static napi_value method_reset(napi_env env, napi_callback_info info) {
  napi_value args[1], result;
  node_cpu *cpu;
  uint32_t entry;
  if (!lock_instance(env, info, 1, args, &cpu)) return NULL;
  if (!get_uint32(env, args[0], "entryWord must be uint32", &entry))
    return finish_call(env, cpu, NULL);
  s9_reset(entry);
  result = undefined_value(env);
  return finish_call(env, cpu, result);
}

static napi_value method_load_group(napi_env env, napi_callback_info info) {
  napi_value args[1], result;
  node_cpu *cpu;
  uint32_t group;
  if (!lock_instance(env, info, 1, args, &cpu)) return NULL;
  if (!get_uint32(env, args[0], "group must be uint32", &group))
    return finish_call(env, cpu, NULL);
  if (napi_create_uint32(env, s9_load_group(group), &result) != napi_ok)
    return finish_call(env, cpu, NULL);
  return finish_call(env, cpu, result);
}

static napi_value method_read(napi_env env, napi_callback_info info) {
  napi_value args[2], result;
  node_cpu *cpu;
  uint32_t space, address;
  if (!lock_instance(env, info, 2, args, &cpu)) return NULL;
  if (!get_uint32(env, args[0], "space must be uint32", &space) ||
      !get_uint32(env, args[1], "wordAddress must be uint32", &address))
    return finish_call(env, cpu, NULL);
  uint32_t value = s9_read(space, address);
  if (cpu->hook_failed) return finish_call(env, cpu, NULL);
  if (napi_create_uint32(env, value, &result) != napi_ok)
    return finish_call(env, cpu, NULL);
  return finish_call(env, cpu, result);
}

static napi_value method_write(napi_env env, napi_callback_info info) {
  napi_value args[3], result;
  node_cpu *cpu;
  uint32_t space, address;
  uint16_t value;
  if (!lock_instance(env, info, 3, args, &cpu)) return NULL;
  if (!get_uint32(env, args[0], "space must be uint32", &space) ||
      !get_uint32(env, args[1], "wordAddress must be uint32", &address) ||
      !get_uint16(env, args[2], "value must be uint16", &value))
    return finish_call(env, cpu, NULL);
  s9_write(space, address, value);
  if (cpu->hook_failed) return finish_call(env, cpu, NULL);
  result = undefined_value(env);
  return finish_call(env, cpu, result);
}

static napi_value method_get(napi_env env, napi_callback_info info) {
  napi_value args[1], result;
  node_cpu *cpu;
  uint32_t field;
  if (!lock_instance(env, info, 1, args, &cpu)) return NULL;
  if (!get_uint32(env, args[0], "field must be uint32", &field))
    return finish_call(env, cpu, NULL);
  if (napi_create_uint32(env, s9_get(field), &result) != napi_ok)
    return finish_call(env, cpu, NULL);
  return finish_call(env, cpu, result);
}

static napi_value method_set(napi_env env, napi_callback_info info) {
  napi_value args[2], result;
  node_cpu *cpu;
  uint32_t field, value;
  if (!lock_instance(env, info, 2, args, &cpu)) return NULL;
  if (!get_uint32(env, args[0], "field must be uint32", &field) ||
      !get_uint32(env, args[1], "value must be uint32", &value))
    return finish_call(env, cpu, NULL);
  s9_set(field, value);
  result = undefined_value(env);
  return finish_call(env, cpu, result);
}

static int set_uint32_property(napi_env env, napi_value object, const char *name, uint32_t value) {
  napi_value property;
  return napi_create_uint32(env, value, &property) == napi_ok &&
         napi_set_named_property(env, object, name, property) == napi_ok;
}

static napi_value method_state(napi_env env, napi_callback_info info) {
  static const char *names[16] = {
    "pc", "status", "steps", "lastPc", "lastOpcode", "faultAddress",
    "ioReads", "ioWrites", "dmaCount", "pcmCount", "traceCount", "features",
    "breakPc", "lastGroup", "activeGroups", "romAuditMask"
  };
  napi_value result, registers, register_value;
  node_cpu *cpu;
  if (!lock_instance(env, info, 0, NULL, &cpu)) return NULL;
  if (napi_create_object(env, &result) != napi_ok)
    return finish_call(env, cpu, NULL);
  for (uint32_t field = 0; field < 16; field++) {
    if (!set_uint32_property(env, result, names[field], s9_get(field)))
      return finish_call(env, cpu, NULL);
  }
  if (napi_create_array_with_length(env, 8, &registers) != napi_ok)
    return finish_call(env, cpu, NULL);
  for (uint32_t index = 0; index < 8; index++) {
    if (napi_create_uint32(env, s9_get(S9_R0_FIELD + index), &register_value) != napi_ok ||
        napi_set_element(env, registers, index, register_value) != napi_ok)
      return finish_call(env, cpu, NULL);
  }
  if (napi_set_named_property(env, result, "registers", registers) != napi_ok ||
      !set_uint32_property(env, result, "sarValue", s9_get(S9_SAR_VALUE)) ||
      !set_uint32_property(env, result, "eventCount", s9_get(S9_EVENT_COUNT)))
    return finish_call(env, cpu, NULL);
  return finish_call(env, cpu, result);
}

static napi_value method_step(napi_env env, napi_callback_info info) {
  napi_value result;
  node_cpu *cpu;
  if (!lock_instance(env, info, 0, NULL, &cpu)) return NULL;
  uint32_t status = s9_step();
  if (cpu->hook_failed) return finish_call(env, cpu, NULL);
  if (napi_create_uint32(env, status, &result) != napi_ok)
    return finish_call(env, cpu, NULL);
  return finish_call(env, cpu, result);
}

static napi_value method_run(napi_env env, napi_callback_info info) {
  napi_value args[1], result;
  node_cpu *cpu;
  uint32_t budget, before, executed, status;
  if (!lock_instance(env, info, 1, args, &cpu)) return NULL;
  if (!get_uint32(env, args[0], "instructionBudget must be uint32", &budget))
    return finish_call(env, cpu, NULL);
  before = s9_get(S9_STEPS);
  if (cpu->read_hook || cpu->write_hook) {
    while ((uint32_t)(s9_get(S9_STEPS) - before) < budget &&
           s9_get(S9_STATUS) == S9_OK && !cpu->hook_failed)
      s9_step();
  } else {
    s9_run(budget);
  }
  if (cpu->hook_failed) return finish_call(env, cpu, NULL);
  executed = (uint32_t)(s9_get(S9_STEPS) - before);
  status = s9_get(S9_STATUS);
  if (napi_create_object(env, &result) != napi_ok ||
      !set_uint32_property(env, result, "executed", executed) ||
      !set_uint32_property(env, result, "status", status))
    return finish_call(env, cpu, NULL);
  return finish_call(env, cpu, result);
}

static napi_value method_clear_status(napi_env env, napi_callback_info info) {
  napi_value result;
  node_cpu *cpu;
  if (!lock_instance(env, info, 0, NULL, &cpu)) return NULL;
  s9_clear_status();
  result = undefined_value(env);
  return finish_call(env, cpu, result);
}

static napi_value method_close(napi_env env, napi_callback_info info) {
  napi_value self, result;
  node_cpu *cpu;
  size_t argc = 0;
  if (napi_get_cb_info(env, info, &argc, NULL, &self, NULL) != napi_ok ||
      napi_unwrap(env, self, (void **)&cpu) != napi_ok || !cpu)
    return NULL;
  if (pthread_mutex_trylock(&cpu_lock) != 0) {
    napi_throw_error(env, NULL, "native CPU is already executing");
    return NULL;
  }
  if (!cpu->closed) {
    s9_set_hooks(NULL, NULL);
    if (active_cpu == cpu) active_cpu = NULL;
    cpu->closed = 1;
    delete_hooks(cpu);
  }
  pthread_mutex_unlock(&cpu_lock);
  result = undefined_value(env);
  return result;
}

static void finalize_cpu(napi_env env, void *data, void *hint) {
  node_cpu *cpu = data;
  (void)env;
  (void)hint;
  pthread_mutex_lock(&cpu_lock);
  if (!cpu->closed) {
    s9_set_hooks(NULL, NULL);
    if (active_cpu == cpu) active_cpu = NULL;
    cpu->closed = 1;
    delete_hooks(cpu);
  }
  pthread_mutex_unlock(&cpu_lock);
  free(cpu);
}

static napi_value create_cpu(napi_env env, napi_callback_info info) {
  napi_value args[1], options, hooks, object;
  napi_valuetype type;
  size_t argc = 1;
  uint32_t entry, features_value;
  byte_view views[3];
  node_cpu *cpu = NULL;
  bool has_hooks;
  if (napi_get_cb_info(env, info, &argc, args, NULL, NULL) != napi_ok) return NULL;
  if (argc == 0) {
    if (napi_create_object(env, &options) != napi_ok) return NULL;
  } else {
    options = args[0];
    if (!is_non_null_object(env, options)) {
      napi_throw_type_error(env, NULL, "options must be an object");
      return NULL;
    }
  }
  if (!get_optional_uint32(env, options, "entry", 0, &entry) ||
      !get_optional_uint32(env, options, "features", S9_TRACE_ENABLE, &features_value) ||
      !read_image_properties(env, options, views)) return NULL;
  if (pthread_mutex_trylock(&cpu_lock) != 0) {
    napi_throw_error(env, NULL, "native CPU is already executing");
    return NULL;
  }
  if (active_cpu) {
    pthread_mutex_unlock(&cpu_lock);
    napi_throw_error(env, NULL, "only one native CPU may be live in a process");
    return NULL;
  }
  cpu = calloc(1, sizeof(*cpu));
  if (!cpu) {
    pthread_mutex_unlock(&cpu_lock);
    napi_throw_error(env, NULL, "native CPU allocation failed");
    return NULL;
  }
  cpu->env = env;
  active_cpu = cpu;
  s9_set_hooks(NULL, NULL);
  s9_reset(entry);
  for (uint32_t kind = 0; kind < 3; kind++) s9_blob_commit(kind, 0);
  if (!commit_images(env, views)) goto fail;
  s9_set(S9_FEATURES, features_value);
  if (napi_has_named_property(env, options, "hooks", &has_hooks) != napi_ok) goto fail;
  if (has_hooks) {
    if (napi_get_named_property(env, options, "hooks", &hooks) != napi_ok ||
        napi_typeof(env, hooks, &type) != napi_ok) goto fail;
    if (type != napi_undefined && !is_non_null_object(env, hooks)) {
      napi_throw_type_error(env, NULL, "hooks must be an object");
      goto fail;
    }
    if (type == napi_object &&
        (!set_hook_reference(env, hooks, "read", &cpu->read_hook) ||
         !set_hook_reference(env, hooks, "write", &cpu->write_hook))) goto fail;
  }
  s9_set_hooks(cpu->read_hook ? host_read : NULL, cpu->write_hook ? host_write : NULL);
  if (napi_create_object(env, &object) != napi_ok) goto fail;
  napi_property_descriptor methods[] = {
    {"loadImages", NULL, method_load_images, NULL, NULL, NULL, napi_default, NULL},
    {"loadPram", NULL, method_load_pram, NULL, NULL, NULL, napi_default, NULL},
    {"reset", NULL, method_reset, NULL, NULL, NULL, napi_default, NULL},
    {"loadGroup", NULL, method_load_group, NULL, NULL, NULL, napi_default, NULL},
    {"read", NULL, method_read, NULL, NULL, NULL, napi_default, NULL},
    {"write", NULL, method_write, NULL, NULL, NULL, napi_default, NULL},
    {"get", NULL, method_get, NULL, NULL, NULL, napi_default, NULL},
    {"set", NULL, method_set, NULL, NULL, NULL, napi_default, NULL},
    {"state", NULL, method_state, NULL, NULL, NULL, napi_default, NULL},
    {"step", NULL, method_step, NULL, NULL, NULL, napi_default, NULL},
    {"run", NULL, method_run, NULL, NULL, NULL, napi_default, NULL},
    {"clearStatus", NULL, method_clear_status, NULL, NULL, NULL, napi_default, NULL},
    {"close", NULL, method_close, NULL, NULL, NULL, napi_default, NULL}
  };
  if (napi_define_properties(env, object, sizeof(methods) / sizeof(methods[0]), methods) != napi_ok ||
      napi_wrap(env, object, cpu, finalize_cpu, NULL, NULL) != napi_ok) goto fail;
  pthread_mutex_unlock(&cpu_lock);
  return object;

fail:
  s9_set_hooks(NULL, NULL);
  active_cpu = NULL;
  delete_hooks(cpu);
  free(cpu);
  pthread_mutex_unlock(&cpu_lock);
  return NULL;
}

NAPI_MODULE_INIT() {
  napi_property_descriptor property = {
    "createCpu", NULL, create_cpu, NULL, NULL, NULL, napi_default, NULL
  };
  NAPI_OR_RETURN(env, napi_define_properties(env, exports, 1, &property));
  return exports;
}
