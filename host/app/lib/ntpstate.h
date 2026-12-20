// T331 P5 (#436): the NTP switch of the Network page. The state is the host's own setting: CFG_NETWORK_NTP_EN, Gideon's "SNTP Enable" in the "Network Settings"
// store, which hostcfg.cc keeps in /Flash/trx/host.cfg with the FTP switch.
#ifndef NTPSTATE_H
#define NTPSTATE_H

// The store's value (ntpstate_board.cc on the board, the bench supplies its own).
bool ntp_state_now(void);
// Switches NTP: sets the store item, writes the store (host.cfg) and effectuates it, so the SNTP client restarts (on) or stops (off) at once.
void ntp_state_set(bool on);

#endif
