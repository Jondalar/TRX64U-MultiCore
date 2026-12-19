// T239.4.2 Mac test (tests/hostapp/https): the switches of stub.cc and fake_trng.cc. https.cc and https_board.cc are compiled unchanged against the
// headers of stub/; these say what the fake machine does.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>
#include <map>

extern bool stub_net;                 // NetworkInterface::DoWeHaveLink() finds an interface
extern bool stub_real_clock;          // the clock is the Mac's (valid); otherwise stub_utc below
extern int64_t stub_utc;              // the fake wall clock, UTC seconds (valid from 2020)
extern int stub_ntp_answer_ms;        // the fake SNTP sets the clock this long after sntp_init, or never (-1)
extern int64_t stub_ntp_time;         // what the answer sets the clock to
extern bool stub_sntp_running;        // the client of sntp_time.cc runs (NTP on in the settings)
extern int stub_sntp_inits, stub_sntp_stops;
extern std::vector<std::string> stub_sntp_servers;   // what sntp_setservername was given, in order
extern bool stub_sntp_unlocked_call;  // an SNTP call came without LOCK_TCPIP_CORE
extern int stub_connects;             // lwip_connect calls (a handshake needs one)
extern int64_t stub_ticks;            // the fake FreeRTOS tick count
extern std::map<std::string, std::string> stub_dns;   // a name the lookup answers with this address (no DNS)
extern bool stub_connect_hang;        // the peer does not answer the SYN (review D3)
extern int64_t stub_select_ms;        // the timeout lwip_select was given last, ms
extern bool stub_peer;                // no socket: a scripted peer answers (review D3), the three below
extern std::string stub_peer_data;    // what it sends
extern int stub_peer_chunk, stub_peer_gap_ms;   // in chunks of this many bytes, one every this many ms of the fake clock
extern int stub_psa_fails;            // psa_crypto_init fails this many more times (review D5)

extern bool trng_fake_health;         // trng_ok(): no health test failed
extern int trng_fake_reads;           // trng_read calls
extern long trng_fake_bytes;          // bytes handed out
extern bool trng_fake_present;        // trng_present(): the gateware has the generator (review D6)
void stub_sntp_answer_running(void);  // the running client (NTP on) answers stub_ntp_answer_ms from now
