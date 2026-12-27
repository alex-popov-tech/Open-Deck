#!/bin/bash
# Sends the Claude plan usage (5-hour and weekly limit) to the Open Deck display.
# Started every 5 minutes on the Mac by launchd (~/Library/LaunchAgents/com.opendeck.claude-usage.plist),
# which runs the copy in ~/Library/Application Support/OpenDeck/.
#
# The limits come with every answer of Claude Code, so this sends one tiny Haiku message. They are
# the limits of the whole plan (Claude Code, desktop app, claude.ai). Only percentages and reset
# times go to the display.
export PATH="$HOME/.local/bin:/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin"
url="${OPENDECK_URL:-http://open-deck.local}/claude"
say() { echo "$(date '+%F %T') $*"; }

# the display is dark at night: no messages (same hours as its night mode)
hour=$((10#$(date +%H)))
[ -z "$OPENDECK_FORCE" ] && [ "$hour" -ge 2 ] && [ "$hour" -lt 9 ] && exit 0

# not at home or display off: do not use up a message
curl -4 -fsS -m 8 "$url" 2>/dev/null | grep -q '"device":"open-deck"' || { say "display not reachable"; exit 0; }

dir="$HOME/Library/Application Support/OpenDeck/empty"   # no project files or project settings
mkdir -p "$dir" && cd "$dir" || exit 1
# perl: stop after 60 s if it hangs (macOS has no "timeout")
out=$(perl -e 'alarm 60; exec @ARGV' claude -p "Reply with: ok" --model haiku --tools "" --strict-mcp-config \
  --setting-sources project --no-session-persistence --output-format stream-json --verbose </dev/null 2>&1)
fields=$(printf '%s\n' "$out" | grep '"rate_limit_event"' | tail -n 1 | jq -r '
  .rate_limit_info.unifiedWindows
  | select(.five_hour.utilization != null and .seven_day.utilization != null)
  | "fiveHourPercent=\([.five_hour.utilization * 100 | round, 100] | min)&fiveHourResetsAt=\(.five_hour.resetsAt | floor)&sevenDayPercent=\([.seven_day.utilization * 100 | round, 100] | min)&sevenDayResetsAt=\(.seven_day.resetsAt | floor)"' 2>/dev/null)
if [ -z "$fields" ]; then
  say "no limits in the answer of Claude Code: $(printf '%s' "$out" | tail -n 1 | cut -c1-300)"
  exit 1
fi
curl -4 -fsS -m 8 -o /dev/null -d "$fields" "$url" || { say "display did not take the values"; exit 1; }
[ -n "$OPENDECK_FORCE" ] && say "sent $fields"
exit 0
