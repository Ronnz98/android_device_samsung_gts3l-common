#include <fcntl.h>
#include <new>
#include <stdint.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

namespace android {
    class MemoryDealer {
    public:
        // Der echte Android 13 Konstruktor erwartet size_t (64-Bit auf arm64)
        MemoryDealer(size_t size, const char* name, uint32_t flags);
    };
}

// Exaktes arm64-ABI-Layout für std::optional<std::unique_ptr<WakeLock>> (16 Bytes: x0=0, x1=0)
struct OptionalWakeLockRet {
    uintptr_t ptr;
    uintptr_t has_value;
};

extern "C" {
    // Dieser Shim fängt das alte 32-Bit-Symbol (j = uint32_t) ab, das Samsungs RIL sucht,
    // und leitet es sicher an den modernen 64-Bit-Konstruktor weiter.
    void* _ZN7android10MemoryDealerC1EjPKcj(void* obj, uint32_t size, const char* name, uint32_t flags) {
        size_t size64 = static_cast<size_t>(size);
        android::MemoryDealer* dealer = new (obj) android::MemoryDealer(size64, name, flags);
        return dealer;
    }

    // Fängt android::wakelock::WakeLock::tryGet(std::string const&) ab
    // Verhindert das Blockieren von libril.so in waitForService("ISystemSuspend/default")
    OptionalWakeLockRet _ZN7android8wakelock8WakeLock6tryGetERKNSt3__112basic_stringIcNS2_11char_traitsIcEENS2_9allocatorIcEEEE(
            const void* /*name*/) {
        return {0, 0};
    }

    // Fängt acquire_wake_lock ab und schreibt direkt in den 3.18-Kernel-Sysfs-Knoten,
    // um das Endlos-Warten auf android.system.suspend.ISystemSuspend/default zu verhindern.
    int acquire_wake_lock(int /*lock*/, const char* id) {
        if (!id) return -1;
        int fd = open("/sys/power/wake_lock", O_WRONLY | O_CLOEXEC);
        if (fd >= 0) {
            write(fd, id, strlen(id));
            close(fd);
        }
        return 0;
    }

    // Fängt release_wake_lock ab und gibt das Wakelock über /sys/power/wake_unlock wieder frei.
    int release_wake_lock(const char* id) {
        if (!id) return -1;
        int fd = open("/sys/power/wake_unlock", O_WRONLY | O_CLOEXEC);
        if (fd >= 0) {
            write(fd, id, strlen(id));
            close(fd);
        }
        return 0;
    }
}
