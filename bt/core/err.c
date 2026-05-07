#include "bluecast/types.h"

const char *bc_strerror(bc_err_t err) {
    switch (err) {
    case BC_OK:          return "success";
    case BC_ERR_INIT:    return "initialization failed";
    case BC_ERR_NODEV:   return "device not found";
    case BC_ERR_CONNECT: return "connection failed";
    case BC_ERR_AUDIO:   return "audio error";
    case BC_ERR_CODEC:   return "codec error";
    case BC_ERR_IO:      return "I/O error";
    case BC_ERR_NOMEM:   return "out of memory";
    case BC_ERR_TIMEOUT: return "timeout";
    case BC_ERR_PERM:    return "permission denied";
    case BC_ERR_INVAL:   return "invalid argument";
    default:             return "unknown error";
    }
}
