// vulkan.adreno-nopush.so: the device's own Qualcomm Vulkan driver with VK_KHR_push_descriptor hidden.
//
// Why: Qualcomm's driver 512.676.53 writes into memory it already freed after vkCmdPushDescriptorSetWithTemplate, which
// crashes Eden and Eden Duo after some minutes of play (eden-emu pull request 4733 has the proof). Both emulators use plain
// descriptor sets when the extension isn't there, so hiding it avoids the bug. Everything else goes straight to the real driver.
// Eden loads this as a "custom driver" (libadrenotools), so it has to be an Android Vulkan HAL module: it exports HMI.
#include <android/log.h>
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "adreno-nopush", __VA_ARGS__)
#define TAG4(a, b, c, d) (((a) << 24) | ((b) << 16) | ((c) << 8) | (d))

// hardware/hardware.h and hardware/hwvulkan.h (not in the NDK), 64-bit layout.
struct hw_module;
struct hw_device {
    uint32_t tag, version;
    struct hw_module* module;
    uint64_t reserved[12];
    int (*close)(struct hw_device*);
};
struct hw_methods {
    int (*open)(const struct hw_module*, const char* id, struct hw_device** device);
};
struct hw_module {
    uint32_t tag;
    uint16_t module_api_version, hal_api_version;
    const char *id, *name, *author;
    struct hw_methods* methods;
    void* dso;
    uint64_t reserved[32 - 7];
};
struct hwvulkan_device {
    struct hw_device common;
    PFN_vkEnumerateInstanceExtensionProperties EnumerateInstanceExtensionProperties;
    PFN_vkCreateInstance CreateInstance;
    PFN_vkGetInstanceProcAddr GetInstanceProcAddr;
};

static PFN_vkGetInstanceProcAddr real_gipa;
static PFN_vkEnumerateDeviceExtensionProperties real_enumerate;

static VKAPI_ATTR VkResult VKAPI_CALL enumerate(VkPhysicalDevice gpu, const char* layer, uint32_t* count,
                                                VkExtensionProperties* out) {
    uint32_t n = 0, kept = 0;
    VkResult r = real_enumerate(gpu, layer, &n, NULL);
    if (r != VK_SUCCESS || n == 0) {
        *count = n;
        return r;
    }
    VkExtensionProperties* all = calloc(n, sizeof *all);
    if (!all)
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    r = real_enumerate(gpu, layer, &n, all);
    if (r < 0) {
        free(all);
        return r;
    }
    for (uint32_t i = 0; i < n; i++)
        if (strcmp(all[i].extensionName, VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME) != 0)
            all[kept++] = all[i];
    r = VK_SUCCESS;
    if (!out) {
        *count = kept;
        LOG("%u device extensions, %u hidden", kept, n - kept);
    } else {
        if (*count < kept)
            r = VK_INCOMPLETE;
        else
            *count = kept;
        memcpy(out, all, *count * sizeof *all);
    }
    free(all);
    return r;
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL gipa(VkInstance instance, const char* name) {
    if (strcmp(name, "vkGetInstanceProcAddr") == 0)
        return (PFN_vkVoidFunction)gipa;
    PFN_vkVoidFunction f = real_gipa(instance, name);
    if (f && strcmp(name, "vkEnumerateDeviceExtensionProperties") == 0) {
        real_enumerate = (PFN_vkEnumerateDeviceExtensionProperties)f;
        return (PFN_vkVoidFunction)enumerate;
    }
    return f;
}

static void* load_real(void) {
    // The same call libvulkan makes: the vendor namespace, where the driver finds its own libraries.
    void* support = dlopen("libvndksupport.so", RTLD_NOW);
    void* (*load)(const char*, int) = support ? (void* (*)(const char*, int))dlsym(support, "android_load_sphal_library") : NULL;
    void* so = load ? load("vulkan.adreno.so", RTLD_NOW | RTLD_LOCAL) : NULL;
    if (!so) {
        LOG("vendor namespace: %s", load ? dlerror() : "no android_load_sphal_library");
        so = dlopen("/vendor/lib64/hw/vulkan.adreno.so", RTLD_NOW | RTLD_LOCAL);
        if (!so)
            LOG("by path: %s", dlerror());
    }
    return so;
}

static int open_device(const struct hw_module* self, const char* id, struct hw_device** out) {
    static struct hwvulkan_device wrapped;
    (void)self;
    void* so = load_real();
    struct hw_module* module = so ? (struct hw_module*)dlsym(so, "HMI") : NULL;
    if (!module || module->tag != TAG4('H', 'W', 'M', 'T')) {
        LOG("the real driver isn't what I expected");
        return -1;
    }
    struct hw_device* device = NULL;
    int r = module->methods->open(module, id, &device);
    if (r != 0 || !device || device->tag != TAG4('H', 'W', 'D', 'T')) {
        LOG("the real driver didn't open: %d", r);
        return r ? r : -1;
    }
    wrapped = *(struct hwvulkan_device*)device;
    real_gipa = wrapped.GetInstanceProcAddr;
    wrapped.GetInstanceProcAddr = gipa;
    *out = &wrapped.common;
    LOG("in front of %s", module->name ? module->name : "the system driver");
    return 0;
}

static struct hw_methods methods = {open_device};
__attribute__((visibility("default"))) struct hw_module HMI = {
    .tag = TAG4('H', 'W', 'M', 'T'),
    .module_api_version = 1, // HWVULKAN_MODULE_API_VERSION_0_1
    .hal_api_version = 0x100,
    .id = "vulkan",
    .name = "Qualcomm system driver without push descriptors",
    .author = "thor toolkit",
    .methods = &methods,
};
