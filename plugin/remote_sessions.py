"""Read-only session summaries from authenticated Hermes Webapps on other machines.

Credentials stay on the gateway host in its secret store. Gadgets receive titles,
profile names, states, and session IDs, never the credential or transcript.
"""

from __future__ import annotations

import json
import re
from urllib.parse import quote, urlsplit, urlunsplit

from websockets.sync.client import connect

_SECRET = re.compile(r"GADGET_REMOTE_[A-Z0-9_]+_TOKEN\Z")
MAX_SOURCES = 3
MAX_PROFILES = 12
MAX_ROWS = 24


def sources(value) -> list[dict[str, str]]:
    """Only explicit HTTPS Webapp URLs and named secret variables are accepted."""
    if not isinstance(value, list):
        return []
    result = []
    for item in value[:MAX_SOURCES]:
        if not isinstance(item, dict):
            continue
        name, url, secret = (str(item.get(k) or "").strip() for k in ("name", "url", "token_env"))
        try:
            parts = urlsplit(url)
            hostname = parts.hostname
            _ = parts.port
        except ValueError:
            continue
        if (not name or len(name) > 24 or any(ord(c) < 32 for c in name) or
                parts.scheme != "https" or not hostname or parts.username or parts.password or
                parts.query or parts.fragment or not _SECRET.fullmatch(secret)):
            continue
        result.append({"name": name, "url": url.rstrip("/"), "token_env": secret})
    return result


def _rpc(ws, method: str, params: dict, rid: int) -> dict:
    ws.send(json.dumps({"jsonrpc": "2.0", "id": rid, "method": method, "params": params}))
    for _ in range(12):  # gateway.ready and notifications may precede a reply
        frame = json.loads(ws.recv(timeout=3))
        if isinstance(frame, dict) and frame.get("id") == rid:
            result = frame.get("result")
            return result if isinstance(result, dict) else {}
    return {}


def fetch(source: dict[str, str], token: str) -> list[dict[str, str]]:
    """One bounded WebSocket read. A missing/expired token returns no rows."""
    if not token:
        return []
    parts = urlsplit(source["url"])
    path = parts.path.rstrip("/") + "/api/ws"
    uri = urlunsplit(("wss", parts.netloc, path, "token=" + quote(token, safe=""), ""))
    try:
        with connect(uri, open_timeout=3, close_timeout=1, max_size=1024 * 1024) as ws:
            roster = _rpc(ws, "profiles.list", {"include_sessions": False}, 1)
            profiles = ["default"]
            for item in roster.get("profiles", []):
                if isinstance(item, dict):
                    profile = str(item.get("name") or item.get("id") or "").strip()
                    if profile and profile not in profiles and len(profiles) < MAX_PROFILES:
                        profiles.append(profile)
            rows: list[dict[str, str]] = []
            for rid, profile in enumerate(profiles, 2):
                result = _rpc(ws, "session.list", {"scope": "stored", "picker": True,
                                                    "limit": 12, "profile": profile}, rid)
                for item in result.get("sessions", []):
                    if not isinstance(item, dict):
                        continue
                    sid = str(item.get("session_id") or item.get("id") or "")[:256]
                    if not sid:
                        continue
                    title = str(item.get("title") or item.get("source") or sid[-4:]).replace("\n", " ")[:80]
                    rows.append({"id": sid[-4:], "session_id": sid, "profile": profile,
                                 "machine": source["name"], "label": f"{source['name']} / {profile} · {title}",
                                 "state": "busy" if item.get("running") else "idle",
                                 "last_active_at": item.get("last_active_at") or item.get("started_at") or 0})
                    if len(rows) >= MAX_ROWS:
                        return rows
            return rows
    except Exception:
        # Never log an exception here: its URL can include the authentication token.
        return []


def merge(local: list[dict], remote: list[dict], limit: int) -> list[dict]:
    order = {"waiting": 0, "busy": 1, "idle": 2}
    def stamp(row):
        try:
            return float(row.get("last_active_at") or 0)
        except (TypeError, ValueError):
            return 0.0
    def rank(row):
        return order.get(row.get("state"), 2), -stamp(row)
    local = sorted(local, key=rank)
    remote = sorted(remote, key=rank)
    # A busy remote machine must not crowd every local conversation off a small
    # gadget screen. Keep room for both sources whenever each has rows.
    local_slots = min(len(local), (limit + 1) // 2) if remote else limit
    selected = local[:local_slots]
    selected += remote[:max(0, limit - len(selected))]
    selected += local[local_slots:max(0, limit - len(selected)) + local_slots]
    return sorted(selected[:limit], key=rank)
