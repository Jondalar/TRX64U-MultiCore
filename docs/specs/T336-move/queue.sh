# queue.sh: repositories of $S/queue.txt one after the other: rerun the newest run's failed jobs until it is green; a refused server (account limit) is tried again
S=$(cd "$(dirname "$0")" && pwd); done_f=$S/queue.done; touch $done_f
last() { gh run list -R trx64-mc/$1 --workflow pipeline.yml --branch main --limit 1 --json databaseId,status,conclusion --jq '.[0]|"\(.databaseId) \(.status) \(.conclusion)"' 2>/dev/null; }
end=$((SECONDS + 28800))
while [ $SECONDS -lt $end ]; do
  left=0
  while read -r r; do
    [ -n "$r" ] || continue; grep -qx "$r" $done_f && continue; left=1
    set -- $(last $r); [ -n "${1:-}" ] || continue
    if [ "$2" != completed ]; then
      while [ "$(gh run view $1 -R trx64-mc/$r --json status --jq .status 2>/dev/null)" != completed ] && [ $SECONDS -lt $end ]; do sleep 60; done; set -- $(last $r); fi
    if [ "$3" = success ]; then echo "$r" >> $done_f; echo "GREEN $r $1"; continue; fi
    why=$(gh run view $1 -R trx64-mc/$r --json jobs --jq '[.jobs[]|select(.conclusion=="failure").name]|join("; ")')
    case "$why" in *"rented server: start"*) gh run rerun $1 -R trx64-mc/$r --failed >/dev/null 2>&1 && echo "rerun $r $1 $(date +%H:%M)"; sleep 240 ;;
      *) echo "$r" >> $done_f; echo "RED $r $1: $why" ;; esac
  done < $S/queue.txt
  [ $left = 1 ] || { [ -f $S/queue.close ] && break; }
  sleep 60
done; echo "queue ends"
