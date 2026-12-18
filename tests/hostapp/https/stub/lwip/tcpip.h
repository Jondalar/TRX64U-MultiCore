// T239.4.2 Mac test: the core lock; stub.cc counts it, the fake SNTP calls check that it is held.
#pragma once
void stub_tcpip_lock(int in);
#define LOCK_TCPIP_CORE() stub_tcpip_lock(1)
#define UNLOCK_TCPIP_CORE() stub_tcpip_lock(0)
