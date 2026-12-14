# Demo script (B-15)

**Not recorded.** Record only from real QNX runs, after rehearsal, with the `QNX LIVE`
banner and a QNX terminal visible. Cut any segment that does not work reliably.

| Time | Screen | Action | Say |
|---|---|---|---|
| 0:00-0:20 | Architecture diagram; `pidin \| grep sentinel` | none | AI may propose movement; a separate QNX system decides |
| 0:20-0:45 | Dashboard and QNX terminal | Button S1 | Requested, approved, applied; the robot follows applied only |
| 0:45-1:15 | Motion table and reason | Button S2 | Confidence 0.999, still rejected: it cannot stop in time |
| 1:15-1:40 | Safety panel | Button S3 | Sensor data goes stale, output goes to zero |
| 1:40-2:10 | Lease bar | Button S4 | Planner killed, lease expires, robot stops |
| 2:10-2:35 | QNX terminal | Button S5, then `qnx_fault.sh kill-core` when prompted | The guard stops on its own clock |
| 2:35-2:55 | Timeline and `report.md` | none | Measured latency, with the environment stated |
| 2:55-3:00 | Closing card | none | Experimental simulation, not safety-certified |

## Checklist before recording

- [ ] All of S1-S5 pass on the target three times in a row, with run folders.
- [ ] `report.md` generated from those runs, at least 1000 samples per metric.
- [ ] No addresses, account names or licence files visible.
- [ ] Under the hackathon time limit; link is public.
