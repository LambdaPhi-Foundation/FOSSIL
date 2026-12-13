#include <windows.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdint.h>

/* ============================================================================
 * Type Layouts (must match FOSSIL codegen output)
 * ============================================================================ */

/* Str = { ptr[u8], u64 } = { i8*, u64 } */
typedef struct {
    const uint8_t* ptr;
    uint64_t len;
} FossilStr;

/* ErrorKind = enum (unit variants) = { i32 } */
typedef int32_t FossilErrorKind;

/* Error = { ErrorKind, Str } = { i32, { i8*, u64 } } = { i32, i8*, u64 } */
typedef struct {
    FossilErrorKind kind;
    FossilStr message;
} FossilError;

/* Result[u64, Error] = { i32 tag, u64 ok, Error err }
 * tag: 0 = Ok(u64), 1 = Err(Error)
 */
typedef struct {
    int32_t tag;
    union {
        uint64_t ok;
        FossilError err;
    } payload;
} FossilResult_u64_Error;

/* Result[ptr[u8], Error] = { i32 tag, ptr ok, Error err } */
typedef struct {
    int32_t tag;
    union {
        uint8_t* ok;
        FossilError err;
    } payload;
} FossilResult_ptr_Error;

/* Result[void, Error] = { i32 tag, Error err } */
typedef struct {
    int32_t tag;
    FossilError err;
} FossilResult_void_Error;

/* ============================================================================
 * Global State
 * ============================================================================ */

static HANDLE g_stdout = NULL;
static HANDLE g_stderr = NULL;
static HANDLE g_stdin = NULL;

/* ============================================================================
 * Helper: Error Construction
 * ============================================================================ */

static FossilError make_error(FossilErrorKind kind, const char* msg) {
    FossilError err = {0};
    err.kind = kind;
    if (msg) {
        size_t len = strlen(msg);
        err.message.ptr = (const uint8_t*)msg;
        err.message.len = (uint64_t)len;
    } else {
        err.message.ptr = NULL;
        err.message.len = 0;
    }
    return err;
}

static FossilResult_u64_Error make_ok_u64(uint64_t val) {
    FossilResult_u64_Error res = {0};
    res.tag = 0;
    res.payload.ok = val;
    return res;
}

static FossilResult_u64_Error make_err_u64(FossilError err) {
    FossilResult_u64_Error res = {0};
    res.tag = 1;
    res.payload.err = err;
    return res;
}

static FossilResult_ptr_Error make_ok_ptr(uint8_t* ptr) {
    FossilResult_ptr_Error res = {0};
    res.tag = 0;
    res.payload.ok = ptr;
    return res;
}

static FossilResult_ptr_Error make_err_ptr(FossilError err) {
    FossilResult_ptr_Error res = {0};
    res.tag = 1;
    res.payload.err = err;
    return res;
}

static FossilResult_void_Error make_ok_void(void) {
    FossilResult_void_Error res = {0};
    res.tag = 0;
    return res;
}

static FossilResult_void_Error make_err_void(FossilError err) {
    FossilResult_void_Error res = {0};
    res.tag = 1;
    res.err = err;
    return res;
}

/* ============================================================================
 * CORE.io Implementation
 * ============================================================================ */

void core_io_init(void) {
    g_stdout = GetStdHandle(STD_OUTPUT_HANDLE);
    g_stderr = GetStdHandle(STD_ERROR_HANDLE);
    g_stdin = GetStdHandle(STD_INPUT_HANDLE);
}

FossilResult_u64_Error core_io_write_stdout(const uint8_t* buf, uint64_t len) {
    if (!g_stdout) core_io_init();
    if (!g_stdout || g_stdout == INVALID_HANDLE_VALUE) {
        return make_err_u64(make_error(13, "stdout not connected"));  // NotConnected
    }

    DWORD written = 0;
    BOOL ok = WriteConsoleA(g_stdout, buf, (DWORD)len, &written, NULL);
    if (!ok) {
        ok = WriteFile(g_stdout, buf, (DWORD)len, &written, NULL);
    }
    if (ok) {
        return make_ok_u64((uint64_t)written);
    } else {
        return make_err_u64(make_error(16, "WriteFile failed"));  // Other
    }
}

FossilResult_u64_Error core_io_write_stderr(const uint8_t* buf, uint64_t len) {
    if (!g_stderr) core_io_init();
    if (!g_stderr || g_stderr == INVALID_HANDLE_VALUE) {
        return make_err_u64(make_error(13, "stderr not connected"));  // NotConnected
    }

    DWORD written = 0;
    BOOL ok = WriteConsoleA(g_stderr, buf, (DWORD)len, &written, NULL);
    if (!ok) {
        ok = WriteFile(g_stderr, buf, (DWORD)len, &written, NULL);
    }
    if (ok) {
        return make_ok_u64((uint64_t)written);
    } else {
        return make_err_u64(make_error(16, "WriteFile failed"));  // Other
    }
}

FossilResult_void_Error core_io_flush_stdout(void) {
    if (!g_stdout) core_io_init();
    if (!g_stdout || g_stdout == INVALID_HANDLE_VALUE) {
        return make_err_void(make_error(13, "stdout not connected"));
    }
    FlushFileBuffers(g_stdout);
    return make_ok_void();
}

FossilResult_void_Error core_io_flush_stderr(void) {
    if (!g_stderr) core_io_init();
    if (!g_stderr || g_stderr == INVALID_HANDLE_VALUE) {
        return make_err_void(make_error(13, "stderr not connected"));
    }
    FlushFileBuffers(g_stderr);
    return make_ok_void();
}

/* ============================================================================
 * CORE.alloc Implementation (CRT _aligned_malloc / _aligned_free)
 * ============================================================================ */

FossilResult_ptr_Error core_alloc_malloc(uint64_t size, uint64_t align) {
    if (align == 0) align = 16;
    void* ptr = _aligned_malloc((size_t)size, (size_t)align);
    if (ptr) {
        return make_ok_ptr((uint8_t*)ptr);
    } else {
        return make_err_ptr(make_error(24, "out of memory"));  // Other (OOM)
    }
}

void core_alloc_free(uint8_t* ptr, uint64_t size, uint64_t align) {
    (void)size; (void)align;  // _aligned_free doesn't need size/align
    if (ptr) {
        _aligned_free(ptr);
    }
}

FossilResult_ptr_Error core_alloc_realloc(uint8_t* ptr, uint64_t old_size, uint64_t new_size, uint64_t align) {
    (void)old_size;
    if (align == 0) align = 16;
    void* new_ptr = _aligned_realloc(ptr, (size_t)new_size, (size_t)align);
    if (new_ptr) {
        return make_ok_ptr((uint8_t*)new_ptr);
    } else {
        return make_err_ptr(make_error(24, "out of memory"));  // Other (OOM)
    }
}

void core_alloc_init(void) {
    /* Nothing needed for CRT allocator */
}

/* ============================================================================
 * CORE.panic Implementation
 * ============================================================================ */

void platform_write_stderr(const uint8_t* msg_ptr, uint64_t msg_len) {
    if (!g_stderr) core_io_init();
    if (g_stderr && g_stderr != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(g_stderr, msg_ptr, (DWORD)msg_len, &written, NULL);
    }
}

void platform_abort(void) {
    ExitProcess(1);
}

/* ============================================================================
 * CORE.fmt Intrinsics (int_to_str, uint_to_str, float_to_str, ptr_to_str)
 * ============================================================================ */

/* FormatSpec layout from FOSSIL:
 * struct FormatSpec {
 *     u64 width;
 *     [usize, void] precision;  // Option[usize] = { i32 tag, usize value }
 *     u8 fill;
 *     Align align;  // enum = i32
 *     Sign sign;    // enum = i32
 *     Base base;    // enum = i32
 *     bool uppercase;
 * }
 * We'll parse this minimally for now.
 */
typedef struct {
    uint64_t width;
    int32_t precision_tag;
    uint64_t precision_val;
    uint8_t fill;
    int32_t align;
    int32_t sign;
    int32_t base;
    uint8_t uppercase;
} FossilFormatSpec;

static int format_int(char* buf, size_t buf_size, int64_t val, const FossilFormatSpec* spec) {
    int base = 10;
    if (spec) {
        switch (spec->base) {
            case 0: base = 2; break;   // Bin
            case 1: base = 8; break;   // Oct
            case 2: base = 10; break;  // Dec
            case 3: base = 16; break;  // Hex
        }
    }
    return snprintf(buf, buf_size, "%lld", (long long)val);
}

static int format_uint(char* buf, size_t buf_size, uint64_t val, const FossilFormatSpec* spec) {
    int base = 10;
    if (spec) {
        switch (spec->base) {
            case 0: base = 2; break;
            case 1: base = 8; break;
            case 2: base = 10; break;
            case 3: base = 16; break;
        }
    }
    return snprintf(buf, buf_size, "%llu", (unsigned long long)val);
}

static int format_float(char* buf, size_t buf_size, double val, const FossilFormatSpec* spec) {
    (void)spec;
    return snprintf(buf, buf_size, "%g", val);
}

static int format_ptr(char* buf, size_t buf_size, const void* ptr, const FossilFormatSpec* spec) {
    (void)spec;
    return snprintf(buf, buf_size, "%p", ptr);
}

uint64_t int_to_str(int64_t val, uint8_t* buf, const FossilFormatSpec* spec) {
    char tmp[64];
    int len = format_int(tmp, sizeof(tmp), val, spec);
    if (len > 0) {
        memcpy(buf, tmp, (size_t)len);
    }
    return (uint64_t)len;
}

uint64_t uint_to_str(uint64_t val, uint8_t* buf, const FossilFormatSpec* spec) {
    char tmp[64];
    int len = format_uint(tmp, sizeof(tmp), val, spec);
    if (len > 0) {
        memcpy(buf, tmp, (size_t)len);
    }
    return (uint64_t)len;
}

uint64_t float_to_str(double val, uint8_t* buf, const FossilFormatSpec* spec) {
    char tmp[128];
    int len = format_float(tmp, sizeof(tmp), val, spec);
    if (len > 0) {
        memcpy(buf, tmp, (size_t)len);
    }
    return (uint64_t)len;
}

uint64_t ptr_to_str(const void* val, uint8_t* buf, const FossilFormatSpec* spec) {
    char tmp[64];
    int len = format_ptr(tmp, sizeof(tmp), val, spec);
    if (len > 0) {
        memcpy(buf, tmp, (size_t)len);
    }
    return (uint64_t)len;
}