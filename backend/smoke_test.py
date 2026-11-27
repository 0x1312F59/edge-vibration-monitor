#!/usr/bin/env python3
"""Checks a running backend end to end: the dashboard is provisioned and every
panel's query returns data from InfluxDB through Grafana.

    docker compose --profile demo up -d
    python3 smoke_test.py [--url http://localhost:3000] [--device sim-fan]

Uses the Grafana credentials from .env. Standard library only.
"""

import argparse
import base64
import json
import pathlib
import sys
import urllib.request


def load_env(path):
    env = {}
    for line in pathlib.Path(path).read_text().splitlines():
        line = line.strip()
        if line and not line.startswith("#") and "=" in line:
            key, value = line.split("=", 1)
            env[key] = value
    return env


def request(url, auth, body=None):
    req = urllib.request.Request(url, data=json.dumps(body).encode() if body else None,
                                 headers={"Authorization": auth, "Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=30) as resp:
        return json.loads(resp.read())


def rows(frames):
    """Number of rows across all returned frames."""
    total = 0
    for frame in frames:
        values = frame.get("data", {}).get("values", [])
        total += len(values[0]) if values else 0
    return total


def main():
    here = pathlib.Path(__file__).parent
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--url", default="http://localhost:3000")
    parser.add_argument("--device", default="sim-fan")
    parser.add_argument("--env", default=str(here / ".env"))
    args = parser.parse_args()

    env = load_env(args.env)
    token = base64.b64encode(f"{env['GRAFANA_USER']}:{env['GRAFANA_PASSWORD']}".encode()).decode()
    auth = f"Basic {token}"

    dashboard = request(f"{args.url}/api/dashboards/uid/edge-vibration", auth)["dashboard"]
    print(f"dashboard '{dashboard['title']}' provisioned with {len(dashboard['panels'])} panels")

    failures = 0
    for panel in dashboard["panels"]:
        for target in panel.get("targets", []):
            query = target["query"].replace("${device}", args.device)
            body = {"from": "now-15m", "to": "now",
                    "queries": [{"refId": "A", "datasource": target["datasource"], "query": query,
                                 "intervalMs": 5000, "maxDataPoints": 500}]}
            result = request(f"{args.url}/api/ds/query", auth, body)["results"]["A"]
            count = rows(result.get("frames", []))
            ok = "error" not in result and count > 0
            failures += not ok
            detail = result.get("error", f"{count} rows")
            print(f"  {'ok  ' if ok else 'FAIL'} {panel['title']}: {detail}")

    if failures:
        print(f"{failures} panel(s) returned no data")
        sys.exit(1)
    print("all panels return data")


if __name__ == "__main__":
    main()
