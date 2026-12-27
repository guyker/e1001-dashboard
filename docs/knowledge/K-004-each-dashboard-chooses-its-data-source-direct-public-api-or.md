---
id: K-004
kind: decision
title: "Each dashboard chooses its data source: direct public API or the user's own server"
area: [dashboards, firmware]
status: active
created: 2026-12-27
reviewed: 2026-12-27
cites:
  - path: DESIGN.md
    symbol: "Data sources"
  - path: config/device.example.json
---

**Fact:** `settings.source` is per dashboard: a name from the dashboard's `direct_sources` (its `fetch_direct` calls a public API, e.g. `open-meteo`) or `"server"` (the framework GETs `{base_url}/v1/dashboards/{id}?schema=N` with a bearer token, checks the `{id, schema, generated_at, data}` envelope, then the dashboard's portable `parse` validates `data`). Both paths fill the same `Model`, so view, cache, and stale/error handling are source-agnostic. Chosen by the user ("hybrid") on 2026-12-27; contract version 1 in `DESIGN.md` Data sources.

**Why it matters:** Server dashboards must keep `server.schema.json`, `parse.cpp`, its unit test, and the sample-server payload in step with `kSchemaVersion`; a mismatch is a `parse_error` that keeps the cached model rather than a crash. The server token and direct API keys are secrets and belong only in `config/device.json`.

**Rejected:** Direct APIs only (no OAuth or multi-service dashboards, keys on the device). Server only (every dashboard needs a running server). Server-rendered bitmaps (breaks the shared top bar, UI kit, and preview).
