// Wrap lwIP's dns_clear_cache() to hold the TCPIP core lock.
//
// arduino-esp32 3.3.11 calls dns_clear_cache() directly from
// NetworkManager::hostByName() without LOCK_TCPIP_CORE() whenever IPv4/IPv6
// interface state changes (upstream espressif/arduino-esp32#13055). If an
// async DNS lookup is in flight (such as SNTP after Wi-Fi join),
// dns_clear_cache() invokes its callback inline on the caller's task, tripping
// LWIP_ASSERT_CORE_LOCKED() in sys_untimeout() or udp_new_ip_type().
#if defined(ESP_PLATFORM)

#include <lwip/opt.h>
#include <lwip/tcpip.h>
#include <stdbool.h>

extern void __real_dns_clear_cache(void);

#if !LWIP_TCPIP_CORE_LOCKING
static void runRealDnsClearCache(void* arg) {
  (void)arg;
  __real_dns_clear_cache();
}
#endif

void __wrap_dns_clear_cache(void) {
#if LWIP_TCPIP_CORE_LOCKING
  const bool needLock = !sys_thread_tcpip(LWIP_CORE_LOCK_QUERY_HOLDER);
  if (needLock) {
    LOCK_TCPIP_CORE();
  }
  __real_dns_clear_cache();
  if (needLock) {
    UNLOCK_TCPIP_CORE();
  }
#else
  if (sys_thread_tcpip(LWIP_CORE_LOCK_QUERY_HOLDER)) {
    __real_dns_clear_cache();
  } else {
    tcpip_callback_wait(runRealDnsClearCache, NULL);
  }
#endif
}

#endif
