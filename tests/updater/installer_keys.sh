# T351: the keys of the installer's pages as lines of an ue2emu control script; sourced by the emulator scripts of this folder. A page takes keys once it is drawn, and forgets a key that
# was held before: hence the wait behind every expect. The first argument of a question is how many times "down" goes in front of RETURN (0 or none = the answer that is selected).
_ik_q() {   # text, downs, picture ("" = none)
  printf 'expect-c64 "%s" 300000\nwait 500\n' "$1"
  [ -z "${3:-}" ] || printf 'png %s\n' "$3"
  local i; for ((i = 0; i < ${2:-0}; i++)); do printf 'key down\nwait 200\n'; done
  for ((i = 0; i > ${2:-0}; i--)); do printf 'key up\nwait 200\n'; done
  printf 'key return\n'
}
ik_medium()   { _ik_q "Where to install?" "${1:-0}" "${2:-}"; }        # asked only with two media or more
ik_folder()   { _ik_q "Which folder?" "${1:-0}" "${2:-}"; }          # T383 D8: not asked for a medium without a serial number
ik_power()    { _ik_q "What starts at power-on?" "${1:-0}" "${2:-}"; }
ik_cores()    { _ik_q "Copy the cores?" "${1:-0}" "${2:-}"; }       # asked only with files beside the update file
ik_go() {   # word (install, update, restore), picture: the summary, where Cancel is selected
  printf 'expect-c64 "Ready to %s" 300000\nwait 600\n' "$1"
  [ -z "${2:-}" ] || printf 'png %s\n' "$2"
  printf 'key right\nwait 300\nkey return\n'
}
ik_cancel() {   # word: RETURN on the summary
  printf 'expect-c64 "Ready to %s" 300000\nwait 600\nkey return\nexpect-c64 "Cancelled" 20000\nexpect-c64 "CMD_MACHINE_REBOOT" 20000\nwait 400\n' "$1"
}
ik_install() {   # media (1, or 2 for two and more), files beside the update file (0 or 1): RETURN on every question, then Install
  [ "$1" -lt 2 ] || ik_medium
  ik_folder; ik_power
  [ "$2" = 0 ] || ik_cores
  ik_go install
}
