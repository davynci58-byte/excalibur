#include "excalibur/excalibur.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* NVIDIA NIM provider implementation */

typedef struct {
    const ex_config_t* cfg;
    char api_key[512];
    char model[128];
    char base_url[256];
} nvidia_ctx_t;

static void* nvidia_create(const ex_config_t* cfg) {
    nvidia_ctx_t* ctx = (nvidia_ctx_t*)calloc(1, sizeof(nvidia_ctx_t));
    if (!ctx) return NULL;
    ctx->cfg = cfg;

    const char* key = ex_config_get(cfg, "nvidia.api_key", NULL);
    if (!key) key = getenv("NVIDIA_API_KEY");
    if (key) strncpy(ctx->api_key, key, sizeof(ctx->api_key) - 1);

    const char* model = ex_config_get(cfg, "nvidia.model", "meta/llama-3.1-8b-instruct");
    strncpy(ctx->model, model, sizeof(ctx->model) - 1);

    const char* base = ex_config_get(cfg, "nvidia.base_url",
                                     "https://integrate.api.nvidia.com/v1");
    strncpy(ctx->base_url, base, sizeof(ctx->base_url) - 1);

    return ctx;
}

static void nvidia_destroy(void* p) {
    free(p);
}

static int nvidia_chat(void* p, const char* system_prompt, const char* messages_json,
                       char* out, size_t out_size,
                       int (*on_token)(const char* token, void* userdata),
                       void* userdata) {
    nvidia_ctx_t* ctx = (nvidia_ctx_t*)p;
    if (!ctx || !ctx->api_key[0]) {
        ex_log(EX_LOG_ERROR, "NVIDIA: no API key configured (set NVIDIA_API_KEY or nvidia.api_key)");
        return EX_ERR_CONFIG;
    }

    /* Build request body with NVIDIA's OpenAI-compatible API */
    ex_string_t body = ex_string_create(4096);
    ex_string_append_cstr(&body, "{\n  \"model\": \"");
    ex_string_append_cstr(&body, ctx->model);
    ex_string_append_cstr(&body, "\",\n  \"messages\": [");

    if (system_prompt) {
        ex_string_append_cstr(&body,
            "\n    {\"role\": \"system\", \"content\": \"");
        for (const char* c = system_prompt; *c; c++) {
            if (*c == '"' || *c == '\\') ex_string_append(&body, "\\", 1);
            ex_string_append(&body, c, 1);
        }
        ex_string_append_cstr(&body, "\"},");
    }

    if (messages_json) {
        ex_string_append_cstr(&body, "\n    ");
        ex_string_append_cstr(&body, messages_json);
    }

    ex_string_append_cstr(&body, "\n  ],\n  \"stream\": false,\n  \"temperature\": 0.7\n}\n");

    ex_log(EX_LOG_INFO, "NVIDIA request: model=%s, base=%s, body=%zu bytes",
           ctx->model, ctx->base_url, body.len);

    /* Use curl for HTTP */
    char cmd[8192];
    int n = snprintf(cmd, sizeof(cmd),
        "curl -s -X POST \"%s/chat/completions\" "
        "-H \"Content-Type: application/json\" "
        "-H \"Authorization: Bearer %s\" "
        "-d '%s' 2>/dev/null",
        ctx->base_url, ctx->api_key, body.data);

    ex_string_free(&body);
    if (n >= (int)sizeof(cmd)) return EX_ERR_MEMORY;

    FILE* fp = popen(cmd, "r");
    if (!fp) return EX_ERR_IO;

    char resp[65536];
    size_t resp_len = fread(resp, 1, sizeof(resp) - 1, fp);
    int status = pclose(fp);
    if (status != 0) {
        ex_log(EX_LOG_ERROR, "NVIDIA: curl failed with status %d", status);
        return EX_ERR_PROVIDER;
    }
    resp[resp_len] = '\0';

    ex_log(EX_LOG_DEBUG, "NVIDIA response: %s", resp);

    /* Parse response */
    ex_json_t* jr = ex_json_parse(resp, resp_len);
    if (!jr) {
        /* If error, return raw response */
        strncpy(out, resp, out_size - 1);
        out[out_size - 1] = '\0';
        return EX_OK;
    }

    const char* content = NULL;
    if (jr->type == EX_JSON_OBJECT) {
        /* Check for error field */
        for (size_t i = 0; i < jr->object.count; i++) {
            if (strcmp(jr->object.keys[i].data, "error") == 0) {
                /* Error response */
                ex_string_t err = ex_json_stringify(jr->object.values[i]);
                ex_log(EX_LOG_ERROR, "NVIDIA API error: %s", err.data);
                strncpy(out, err.data, out_size - 1);
                out[out_size - 1] = '\0';
                ex_string_free(&err);
                ex_json_free(jr);
                return EX_ERR_PROVIDER;
            }
        }

        for (size_t i = 0; i < jr->object.count; i++) {
            if (strcmp(jr->object.keys[i].data, "choices") == 0 &&
                jr->object.values[i]->type == EX_JSON_ARRAY &&
                jr->object.values[i]->array.count > 0) {
                ex_json_t* choice = jr->object.values[i]->array.items[0];
                if (choice->type == EX_JSON_OBJECT) {
                    for (size_t j = 0; j < choice->object.count; j++) {
                        const char* k = choice->object.keys[j].data;
                        ex_json_t* v = choice->object.values[j];
                        if ((strcmp(k, "message") == 0 || strcmp(k, "delta") == 0) &&
                            v->type == EX_JSON_OBJECT) {
                            for (size_t kk = 0; kk < v->object.count; kk++) {
                                if (strcmp(v->object.keys[kk].data, "content") == 0 &&
                                    v->object.values[kk]->type == EX_JSON_STRING) {
                                    content = v->object.values[kk]->s.data;
                                    break;
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    if (content) {
        strncpy(out, content, out_size - 1);
        out[out_size - 1] = '\0';
    } else {
        strncpy(out, resp, out_size - 1);
        out[out_size - 1] = '\0';
    }

    ex_json_free(jr);
    return EX_OK;
}

static int nvidia_list_models(void* p, char* out, size_t out_size) {
    (void)p;
    strncpy(out, "meta/llama-3.1-8b-instruct,meta/llama-3.1-70b-instruct,"
                  "mistralai/mistral-7b-instruct,nvidia/nemotron-4-340b-instruct",
            out_size - 1);
    return EX_OK;
}

static const ex_provider_iface_t nvidia_iface = {
    .name = "nvidia",
    .create = nvidia_create,
    .destroy = nvidia_destroy,
    .chat = nvidia_chat,
    .list_models = nvidia_list_models,
};

int ex_provider_nvidia_register(ex_provider_registry_t* reg) {
    return ex_provider_registry_register(reg, &nvidia_iface);
}
