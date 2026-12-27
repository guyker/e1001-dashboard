---
id: K-001
kind: decision
title: "Scheduled updates refresh only the dashboard on screen; switching shows cached data first"
area: [scheduling, power]
status: active
created: 2026-12-27
reviewed: 2026-12-27
cites:
  - path: DESIGN.md
    symbol: "Wake cycle"
---

**Fact:** A timer wake fetches only the current dashboard, using its effective schedule (its own `schedule`, else the device default). Left/Right draw the cached model immediately and fetch only after a 3 s linger if the model is older than that dashboard's interval. Chosen by the user on 2026-12-27 (see `DESIGN.md` Wake cycle).

**Why it matters:** Each Wi-Fi fetch costs seconds awake; refreshing hidden dashboards or fetching before drawing on every switch would multiply battery use and make switching feel slow. Dashboards that are not on screen may therefore show old data when switched to, which the top bar marks as stale.

**Rejected:** Refresh all enabled dashboards on every timer wake (fresher, more battery). Always fetch on switch (slow, most battery). Cache-only switching (stale data until Refresh).
