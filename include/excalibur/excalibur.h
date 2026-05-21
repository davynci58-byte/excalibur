/*
 * excalibur.h — Core header for the Excalibur AI Gateway
 *
 * A lightweight, cross-platform AI agent gateway in C.
 * License: MIT
 */

#ifndef EXCALIBUR_H
#define EXCALIBUR_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef _WIN32
#  ifdef EXCALIBUR_BUILD_DLL
#    define EXCALIBUR_API __declspec(dllexport)
#  else
#    define EXCALIBUR_API __declspec(dllimport)
#  endif
#else
#  define EXCALIBUR_API __attribute__((visibility("default")))
#endif

/* ============================================================
 * Version
 * ============================================================ */
#define EXCALIBUR_VERSION_MAJOR 0
#define EXCALIBUR_VERSION_MINOR 1
#define EXCALIBUR_VERSION_PATCH 0

/* ============================================================
 * Error handling
 * ============================================================ */
typedef enum {
    EX_OK                = 0,
    EX_ERR_MEMORY        = -1,
    EX_ERR_IO            = -2,
    EX_ERR_CONFIG        = -3,
    EX_ERR_PROVIDER      = -4,
    EX_ERR_CHANNEL       = -5,
    EX_ERR_SESSION       = -6,
    EX_ERR_TOOL          = -7,
    EX_ERR_TIMEOUT       = -8,
    EX_ERR_NOT_FOUND     = -9,
    EX_ERR_INVALID       = -10,
    EX_ERR_UNSUPPORTED   = -11,
} ex_error_t;

/* Last error string (thread-local) */
EXCALIBUR_API const char* ex_last_error(void);

/* ============================================================
 * String / Buffer types
 * ============================================================ */
typedef struct {
    char* data;
    size_t len;
    size_t cap;
} ex_string_t;

EXCALIBUR_API ex_string_t ex_string_create(size_t cap);
EXCALIBUR_API void       ex_string_free(ex_string_t* s);
EXCALIBUR_API int        ex_string_append(ex_string_t* s, const char* data, size_t len);
EXCALIBUR_API int        ex_string_append_cstr(ex_string_t* s, const char* cstr);

typedef struct {
    uint8_t* data;
    size_t   len;
    size_t   cap;
} ex_buffer_t;

EXCALIBUR_API ex_buffer_t ex_buffer_create(size_t cap);
EXCALIBUR_API void        ex_buffer_free(ex_buffer_t* b);

/* ============================================================
 * JSON value (lightweight DOM for config/message passing)
 * ============================================================ */
typedef enum {
    EX_JSON_NULL,
    EX_JSON_BOOL,
    EX_JSON_INT,
    EX_JSON_FLOAT,
    EX_JSON_STRING,
    EX_JSON_ARRAY,
    EX_JSON_OBJECT,
} ex_json_type_t;

typedef struct ex_json_value ex_json_t;

struct ex_json_value {
    ex_json_type_t type;
    union {
        bool     b;
        int64_t  i;
        double   f;
        ex_string_t s;
    };
    struct {
        ex_json_t** items;
        size_t      count;
        size_t      cap;
    } array;
    struct {
        ex_string_t* keys;
        ex_json_t**  values;
        size_t       count;
        size_t       cap;
    } object;
};

EXCALIBUR_API ex_json_t* ex_json_parse(const char* str, size_t len);
EXCALIBUR_API void       ex_json_free(ex_json_t* j);
EXCALIBUR_API ex_string_t ex_json_stringify(const ex_json_t* j);

/* ============================================================
 * Configuration
 * ============================================================ */
typedef struct ex_config ex_config_t;

EXCALIBUR_API ex_config_t*  ex_config_load(const char* path);
EXCALIBUR_API void          ex_config_free(ex_config_t* cfg);
EXCALIBUR_API const char*   ex_config_get(const ex_config_t* cfg, const char* key, const char* def);

/* ============================================================
 * AI Provider abstraction
 * ============================================================ */
typedef struct ex_provider ex_provider_t;

/* Provider interface */
typedef struct {
    const char* name;
    /* Create/destroy provider instance */
    void* (*create)(const ex_config_t* cfg);
    void  (*destroy)(void* p);
    /* Chat completion (streaming via callback) */
    int (*chat)(void* p,
                const char*    system_prompt,
                const char*    messages_json,
                char*          out_buf,
                size_t         out_buf_size,
                int            (*on_token)(const char* token, void* userdata),
                void*          userdata);
    /* List available models */
    int (*list_models)(void* p, char* out, size_t out_size);
} ex_provider_iface_t;

/* Provider registry */
typedef struct ex_provider_registry ex_provider_registry_t;

EXCALIBUR_API ex_provider_registry_t* ex_provider_registry_create(void);
EXCALIBUR_API void                    ex_provider_registry_destroy(ex_provider_registry_t* reg);
EXCALIBUR_API int                     ex_provider_registry_register(ex_provider_registry_t* reg,
                                                                     const ex_provider_iface_t* iface);
EXCALIBUR_API int                     ex_provider_registry_unregister(ex_provider_registry_t* reg,
                                                                       const char* name);

/* Built-in providers */
/* Provider implementations */
EXCALIBUR_API int ex_provider_openai_register(ex_provider_registry_t* reg);
EXCALIBUR_API int ex_provider_anthropic_register(ex_provider_registry_t* reg);
EXCALIBUR_API int ex_provider_nvidia_register(ex_provider_registry_t* reg);
EXCALIBUR_API int ex_provider_ollama_register(ex_provider_registry_t* reg);

/* Create provider instance from registry */
EXCALIBUR_API ex_provider_t* ex_provider_create(ex_provider_registry_t* reg, const char* name, const ex_config_t* cfg);
EXCALIBUR_API void           ex_provider_destroy(ex_provider_t* p);
EXCALIBUR_API int            ex_provider_chat(ex_provider_t* p,
                                               const char* system_prompt,
                                               const char* messages_json,
                                               char* out, size_t out_size,
                                               int (*on_token)(const char* token, void* userdata),
                                               void* userdata);

/* ============================================================
 * Channel abstraction (messaging backends)
 * ============================================================ */
typedef struct ex_channel  ex_channel_t;
typedef struct ex_message  ex_message_t;

typedef enum {
    EX_MSG_TEXT,
    EX_MSG_IMAGE,
    EX_MSG_AUDIO,
    EX_MSG_FILE,
    EX_MSG_STICKER,
} ex_msg_type_t;

struct ex_message {
    ex_msg_type_t type;
    const char*   text;         /* For text messages */
    const char*   sender_id;    /* Platform-specific sender ID */
    const char*   chat_id;      /* Platform-specific chat/conversation ID */
    const char*   media_url;    /* For media messages */
    const char*   media_mime;   /* MIME type for media */
    const char*   provider;     /* Provider name the message came from */
    void*         platform_ctx; /* Platform-specific context */
};

typedef struct {
    const char* name;
    /* Lifecycle */
    ex_channel_t* (*create)(const ex_config_t* cfg);
    void          (*destroy)(ex_channel_t* ch);
    /* Connect/disconnect from messaging service */
    int (*connect)(ex_channel_t* ch);
    int (*disconnect)(ex_channel_t* ch);
    /* Send a message to a chat */
    int (*send)(ex_channel_t* ch, const char* chat_id, const char* text);
    /* Send formatted message with attachments */
    int (*send_ex)(ex_channel_t* ch, const char* chat_id, const ex_message_t* msg);
    /* Poll for incoming messages (blocking, timeout_ms) */
    int (*poll)(ex_channel_t* ch, ex_message_t* msg, int timeout_ms);
    /* Set message handler callback */
    void (*set_handler)(ex_channel_t* ch,
                        void (*handler)(const ex_message_t* msg, void* userdata),
                        void* userdata);
} ex_channel_iface_t;

/* Channel registry */
typedef struct ex_channel_registry ex_channel_registry_t;

EXCALIBUR_API ex_channel_registry_t* ex_channel_registry_create(void);
EXCALIBUR_API void                   ex_channel_registry_destroy(ex_channel_registry_t* reg);
EXCALIBUR_API int                    ex_channel_registry_register(ex_channel_registry_t* reg,
                                                                    const ex_channel_iface_t* iface);

/* ============================================================
 * Session management
 * ============================================================ */
typedef struct ex_session ex_session_t;
typedef struct ex_session_store ex_session_store_t;

EXCALIBUR_API ex_session_store_t* ex_session_store_create(const char* db_path);
EXCALIBUR_API void                ex_session_store_destroy(ex_session_store_t* store);
EXCALIBUR_API ex_session_t*       ex_session_store_get(ex_session_store_t* store, const char* id);
EXCALIBUR_API int                 ex_session_store_put(ex_session_store_t* store, ex_session_t* session);
EXCALIBUR_API int                 ex_session_store_delete(ex_session_store_t* store, const char* id);

/* Session helpers */
EXCALIBUR_API ex_session_t*  ex_session_create(const char* id);
EXCALIBUR_API void           ex_session_free(ex_session_t* s);
EXCALIBUR_API void           ex_session_set_context(ex_session_t* s, const char* ctx, size_t len);
EXCALIBUR_API const char*    ex_session_get_context(ex_session_t* s);

/* ============================================================
 * Tool / Plugin system (shared library loader)
 * ============================================================ */
typedef struct ex_tool ex_tool_t;

typedef struct {
    const char* name;
    const char* description;
    /* JSON schema for parameters */
    const char* parameters_json;
} ex_tool_spec_t;

typedef struct {
    /* Callback: execute tool with JSON arguments, write result to out buffer */
    int (*execute)(const ex_tool_spec_t* spec,
                   const char* args_json,
                   char* out, size_t out_size,
                   void* userdata);
    void* userdata;
} ex_tool_callback_t;

EXCALIBUR_API ex_tool_t*      ex_tool_create(const ex_tool_spec_t* spec, ex_tool_callback_t cb);
EXCALIBUR_API void            ex_tool_destroy(ex_tool_t* tool);
EXCALIBUR_API const ex_tool_spec_t* ex_tool_spec(ex_tool_t* tool);
EXCALIBUR_API int             ex_tool_execute(ex_tool_t* tool, const char* args_json,
                                               char* out, size_t out_size);

/* Plugin loader — loads shared libraries exposing tools */
EXCALIBUR_API void* ex_plugin_load(const char* path);
EXCALIBUR_API void  ex_plugin_unload(void* handle);
EXCALIBUR_API int (*ex_plugin_symbol(void* handle, const char* name))(void);

/* ============================================================
 * Logger
 * ============================================================ */
typedef enum {
    EX_LOG_DEBUG,
    EX_LOG_INFO,
    EX_LOG_WARN,
    EX_LOG_ERROR,
} ex_log_level_t;

typedef void (*ex_log_fn)(ex_log_level_t level, const char* msg, void* userdata);

EXCALIBUR_API void ex_log_set_level(ex_log_level_t level);
EXCALIBUR_API void ex_log_set_callback(ex_log_fn cb, void* userdata);
EXCALIBUR_API void ex_log(ex_log_level_t level, const char* fmt, ...);

/* ============================================================
 * Gateway — the main event loop
 * ============================================================ */
typedef struct {
    ex_config_t*            config;
    ex_provider_registry_t* providers;
    ex_channel_registry_t*  channels;
    ex_session_store_t*     sessions;
    bool                    running;
} ex_gateway_t;

EXCALIBUR_API ex_gateway_t* ex_gateway_create(const char* config_path);
EXCALIBUR_API void          ex_gateway_destroy(ex_gateway_t* gw);
EXCALIBUR_API int           ex_gateway_register_provider(ex_gateway_t* gw, const char* name);
EXCALIBUR_API int           ex_gateway_register_channel(ex_gateway_t* gw, const char* name);
EXCALIBUR_API int           ex_gateway_start(ex_gateway_t* gw);
EXCALIBUR_API void          ex_gateway_stop(ex_gateway_t* gw);
EXCALIBUR_API int           ex_gateway_run(ex_gateway_t* gw); /* Blocks until stop */

#endif /* EXCALIBUR_H */
