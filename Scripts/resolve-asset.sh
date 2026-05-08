#!/usr/bin/env bash
# resolve-asset.sh — DCP/FX asset path resolution with fallback.
#
# Chain:  cache → p4 where → credential prompt
#
# Usage:
#   ./resolve-asset.sh Content/VFX/Magma/NS_MagmaFluid.uasset
#   ./resolve-asset.sh --sync Content/VFX/Magma/NS_MagmaFluid.uasset
#
# Exit codes match fallback-pathfinding.lua:
#   0 = resolved (writes absolute path to stdout)
#   1 = credential needed
#   2 = unrecoverable

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="/workspace/DCP/FX"
LUA_SCRIPT="/var/hermes/skills/fallback-pathfinding.lua"
SYNC_MODE=false

if [[ "${1:-}" == "--sync" ]]; then
    SYNC_MODE=true
    shift
fi

RELPATH="${1:-}"
if [[ -z "$RELPATH" ]]; then
    echo '{"found":false,"tier":0,"error":"no_path_provided"}' >&2
    exit 2
fi

# ── Tier 1 & 2: Lua resolver ───────────────────────────────────
RESULT=$(lua "$LUA_SCRIPT" "$RELPATH" 2>&1) || true
EXIT_CODE=$?

FOUND=$(echo "$RESULT" | jq -r '.found // false')
TIER=$(echo "$RESULT" | jq -r '.tier // 0')
RESOLVED_PATH=$(echo "$RESULT" | jq -r '.path // ""')
ERROR=$(echo "$RESULT" | jq -r '.error // ""')

# ── Tier 3: Credential request ─────────────────────────────────
if [[ "$ERROR" == "credential_needed" ]] || [[ $EXIT_CODE -eq 1 ]]; then
    echo "[resolve-asset] Perforce credentials required." >&2

    # Try ticket-based auth first (non-interactive).
    if [[ -n "${P4TICKETS:-}" ]] || [[ -f "$HOME/.p4tickets" ]]; then
        echo "[resolve-asset] Found ticket file — retrying..." >&2
        RESULT=$(lua "$LUA_SCRIPT" "$RELPATH" 2>&1) || true
        FOUND=$(echo "$RESULT" | jq -r '.found // false')
        RESOLVED_PATH=$(echo "$RESULT" | jq -r '.path // ""')

        if [[ "$FOUND" == "true" ]]; then
            echo "$RESOLVED_PATH"
            exit 0
        fi
    fi

    # No ticket available — surface the request.
    echo '{"found":false,"tier":3,"error":"credential_needed","action":"p4_login_required","hint":"Run: p4 login"}' >&2
    exit 1
fi

# ── Success: emit resolved path ─────────────────────────────────
if [[ "$FOUND" == "true" ]] && [[ -n "$RESOLVED_PATH" ]]; then
    echo "$RESOLVED_PATH"

    # Optionally force-sync the file.
    if $SYNC_MODE && command -v p4 &>/dev/null; then
        echo "[resolve-asset] p4 sync -f $RESOLVED_PATH" >&2
        p4 sync -f "$RESOLVED_PATH" 2>&1 | tail -1 >&2 || true
    fi

    exit 0
fi

# ── Unrecoverable ───────────────────────────────────────────────
echo "$RESULT" >&2
exit 2
