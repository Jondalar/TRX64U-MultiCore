// The board's sys_arch.h maps lwIP's OS types onto FreeRTOS; test_dhcprestart.cc runs lwIP's core without the tcpip thread, so plain pointers do.
#ifndef LWIPSTUB_SYS_ARCH_H
#define LWIPSTUB_SYS_ARCH_H
typedef void *sys_sem_t;
typedef void *sys_mutex_t;
typedef void *sys_mbox_t;
typedef void *sys_thread_t;
#define SYS_MBOX_NULL NULL
#define SYS_SEM_NULL NULL
#define sys_mbox_valid(x) (*(x) != NULL)
#define sys_mbox_set_invalid(x) (*(x) = NULL)
#define sys_sem_valid(x) (*(x) != NULL)
#define sys_sem_set_invalid(x) (*(x) = NULL)
#endif
