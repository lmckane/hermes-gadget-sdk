import json

from hermes_gadget_plugin import remote_sessions


def test_source_validation_requires_https_and_named_secret():
    found = remote_sessions.sources([
        {"name": "Homelab", "url": "https://hermes.example.test", "token_env": "GADGET_REMOTE_HOMELAB_TOKEN"},
        {"name": "bad", "url": "http://example.test", "token_env": "GADGET_REMOTE_BAD_TOKEN"},
        {"name": "bad", "url": "https://user@example.test", "token_env": "GADGET_REMOTE_BAD_TOKEN"},
        {"name": "bad", "url": "https://example.test", "token_env": "HOME"},
    ])
    assert [item["name"] for item in found] == ["Homelab"]


def test_remote_summary_reads_profiles_and_stored_sessions(monkeypatch):
    requests = []

    class Socket:
        def __enter__(self):
            return self

        def __exit__(self, *_):
            return False

        def send(self, data):
            requests.append(json.loads(data))

        def recv(self, timeout):
            request = requests[-1]
            if request["method"] == "profiles.list":
                result = {"profiles": [{"name": "default"}, {"name": "ops"}]}
            elif request["params"]["profile"] == "ops":
                result = {"sessions": [{"session_id": "ops-1234", "title": "Deploy check", "running": True}]}
            else:
                result = {"sessions": [{"session_id": "home-5678", "title": "Morning notes"}]}
            return json.dumps({"jsonrpc": "2.0", "id": request["id"], "result": result})

    def connect(uri, **kwargs):
        assert uri.startswith("wss://hermes.example.test/api/ws?token=")
        assert "my-secret" in uri
        return Socket()

    monkeypatch.setattr(remote_sessions, "connect", connect)
    source = {"name": "Homelab", "url": "https://hermes.example.test"}
    rows = remote_sessions.fetch(source, "my-secret")
    assert [(r["profile"], r["state"], r["label"]) for r in rows] == [
        ("default", "idle", "Homelab / default · Morning notes"),
        ("ops", "busy", "Homelab / ops · Deploy check"),
    ]
    assert [r["method"] for r in requests] == ["profiles.list", "session.list", "session.list"]
    assert remote_sessions.merge(rows[:1], rows[1:], 2)[0]["state"] == "busy"


def test_merge_keeps_local_sessions_visible_when_remote_has_many_recent_rows():
    local = [{"id": f"local-{i}", "state": "idle"} for i in range(7)]
    remote = [{"id": f"remote-{i}", "state": "idle", "last_active_at": 1000 + i} for i in range(20)]
    rows = remote_sessions.merge(local, remote, 12)
    assert len(rows) == 12
    assert sum(row["id"].startswith("local") for row in rows) == 6
    assert sum(row["id"].startswith("remote") for row in rows) == 6
