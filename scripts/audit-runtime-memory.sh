#!/usr/bin/env bash
# Read-only process inspection (except for creating a local CSV report).
# Usage: scripts/audit-runtime-memory.sh [minutes=10] [interval_seconds=30]
set -euo pipefail
[[ "$(hostname -s)" == "SubaruWRX" ]] || { echo 'STOP: WReX/SubaruWRX only' >&2; exit 2; }
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
[[ "$root" == "$HOME/development/sidebar-diagnostics-linux" ]] || { echo 'STOP: unexpected project path' >&2; exit 2; }
minutes="${1:-10}"
interval="${2:-30}"
[[ "$minutes" =~ ^[0-9]+$ && "$minutes" -ge 1 && "$minutes" -le 1440 ]] || { echo 'Minutes must be 1–1440' >&2; exit 2; }
[[ "$interval" =~ ^[0-9]+$ && "$interval" -ge 5 && "$interval" -le 120 ]] || { echo 'Interval must be 5–120 seconds' >&2; exit 2; }
PID=''
for proc in /proc/[0-9]*; do
  exe="$(readlink -f "$proc/exe" 2>/dev/null || true)"
  if [[ "$exe" == '/usr/bin/sidebar-diagnostics-kde' ]]; then
    [[ -z "$PID" ]] || { echo 'STOP: multiple installed Sidebar Diagnostics processes running' >&2; exit 2; }
    PID="${proc##*/}"
  fi
done
[[ -n "$PID" ]] || { echo 'STOP: launch the installed Sidebar Diagnostics from KDE first' >&2; exit 2; }
[[ -r "/proc/$PID/smaps_rollup" ]] || { echo 'STOP: cannot read smaps_rollup for the installed process' >&2; exit 2; }
mkdir -p "$root/.runtime"
output="$root/.runtime/memory-audit-$(date +%Y%m%d-%H%M%S)-pid${PID}.csv"
[[ ! -e "$output" ]] || { echo 'STOP: report already exists' >&2; exit 2; }
printf 'timestamp,pid,elapsed_seconds,rss_mib,pss_mib,private_mib,locked_mib,swap_mib,vmlock_kib,cpu_percent_lifetime\n' > "$output"
samples=$(( (minutes * 60) / interval + 1 ))
echo "Monitoring installed process $PID for about $minutes min; every ${interval}s"
echo "Log: $output"
for ((n=0; n<samples; ++n)); do
  if [[ ! -r "/proc/$PID/smaps_rollup" || "$(readlink -f "/proc/$PID/exe" 2>/dev/null || true)" != '/usr/bin/sidebar-diagnostics-kde' ]]; then
    echo 'STOP: monitored process exited or changed' >&2
    exit 1
  fi
  data="$(awk '
    /^Rss:/ {rss=$2}
    /^Pss:/ {pss=$2}
    /^Private_Clean:/ {priv+=$2}
    /^Private_Dirty:/ {priv+=$2}
    /^Locked:/ {locked=$2}
    /^Swap:/ {swap=$2}
    END {printf "%.2f,%.2f,%.2f,%.2f,%.2f", rss/1024,pss/1024,priv/1024,locked/1024,swap/1024}
  ' "/proc/$PID/smaps_rollup")"
  locked_kib="$(awk '/^VmLck:/ {print $2; found=1} END {if (!found) print 0}' "/proc/$PID/status")"
  cpu="$(ps -p "$PID" -o pcpu= | tr -d '[:space:]')"
  elapsed=$((n * interval))
  printf '%s,%s,%s,%s,%s,%s\n' "$(date -Is)" "$PID" "$elapsed" "$data" "$locked_kib" "${cpu:-0}" >> "$output"
  printf '[%3ds] %s MiB (RSS, PSS, private, locked, swapped); CPU lifetime avg %s%%\n' "$elapsed" "$(echo "$data" | tr ',' ' ')" "${cpu:-0}"
  if (( n + 1 < samples )); then sleep "$interval"; fi
done
python3 - "$output" <<'PY_SUMMARY'
import csv,sys
with open(sys.argv[1], newline='') as f: rows=list(csv.DictReader(f))
for key in ('rss_mib','pss_mib','private_mib'):
  v=[float(r[key]) for r in rows]
  print(f'{key}: first {v[0]:.1f} MiB, last {v[-1]:.1f} MiB, min {min(v):.1f}, max {max(v):.1f}, change {v[-1]-v[0]:+.1f}')
print('NOTICE: a short flat trend is encouraging, but cannot rule out all leaks.')
PY_SUMMARY
