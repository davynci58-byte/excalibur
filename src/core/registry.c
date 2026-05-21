#include "excalibur/excalibur.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define MAX_PROVIDERS 32
#define MAX_CHANNELS 16

/* Provider registry */
struct ex_provider_registry {
    const ex_provider_iface_t* interfaces[MAX_PROVIDERS];
    int count;
};

ex_provider_registry_t* ex_provider_registry_create(void) {
    return (ex_provider_registry_t*)calloc(1, sizeof(ex_provider_registry_t));
}

void ex_provider_registry_destroy(ex_provider_registry_t* reg) {
    /* Interfaces themselves are not owned by the registry */
    free(reg);
}

int ex_provider_registry_register(ex_provider_registry_t* reg, const ex_provider_iface_t* iface) {
    if (!reg || !iface || !iface->name) return EX_ERR_INVALID;
    if (reg->count >= MAX_PROVIDERS) return EX_ERR_MEMORY;

    /* Check for duplicate */
    for (int i = 0; i < reg->count; i++) {
        if (strcmp(reg->interfaces[i]->name, iface->name) == 0)
            return EX_ERR_INVALID; /* already registered */
    }

    reg->interfaces[reg->count++] = iface;
    return EX_OK;
}

int ex_provider_registry_unregister(ex_provider_registry_t* reg, const char* name) {
    if (!reg || !name) return EX_ERR_INVALID;
    for (int i = 0; i < reg->count; i++) {
        if (strcmp(reg->interfaces[i]->name, name) == 0) {
            reg->interfaces[i] = reg->interfaces[reg->count - 1];
            reg->count--;
            return EX_OK;
        }
    }
    return EX_ERR_NOT_FOUND;
}

/* Create provider from registered interface */
struct ex_provider {
    const ex_provider_iface_t* iface;
    void* impl; /* provider-specific instance */
};

ex_provider_t* ex_provider_create(ex_provider_registry_t* reg, const char* name, const ex_config_t* cfg) {
    if (!reg || !name) return NULL;
    for (int i = 0; i < reg->count; i++) {
        if (strcmp(reg->interfaces[i]->name, name) == 0) {
            ex_provider_t* p = (ex_provider_t*)malloc(sizeof(ex_provider_t));
            if (!p) return NULL;
            p->iface = reg->interfaces[i];
            p->impl = p->iface->create(cfg);
            if (!p->impl) { free(p); return NULL; }
            return p;
        }
    }
    return NULL;
}

void ex_provider_destroy(ex_provider_t* p) {
    if (!p) return;
    if (p->iface && p->impl) p->iface->destroy(p->impl);
    free(p);
}

int ex_provider_chat(ex_provider_t* p,
                     const char* system_prompt,
                     const char* messages_json,
                     char* out, size_t out_size,
                     int (*on_token)(const char* token, void* userdata),
                     void* userdata) {
    if (!p || !p->iface || !p->iface->chat) return EX_ERR_UNSUPPORTED;
    return p->iface->chat(p->impl, system_prompt, messages_json,
                          out, out_size, on_token, userdata);
}

/* Channel registry */
struct ex_channel_registry {
    const ex_channel_iface_t* interfaces[MAX_CHANNELS];
    int count;
};

ex_channel_registry_t* ex_channel_registry_create(void) {
    return (ex_channel_registry_t*)calloc(1, sizeof(ex_channel_registry_t));
}

void ex_channel_registry_destroy(ex_channel_registry_t* reg) {
    free(reg);
}

int ex_channel_registry_register(ex_channel_registry_t* reg, const ex_channel_iface_t* iface) {
    if (!reg || !iface || !iface->name) return EX_ERR_INVALID;
    if (reg->count >= MAX_CHANNELS) return EX_ERR_MEMORY;
    reg->interfaces[reg->count++] = iface;
    return EX_OK;
}
