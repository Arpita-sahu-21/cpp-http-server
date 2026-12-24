# Benchmarks
Tested with ApacheBench: 5000 requests, 50 concurrent clients, serving the home page (371 bytes), on a local machine (WSL2).

    ab -n 5000 -c 50 http://127.0.0.1:8080/

| Scenario | Iterative | Thread per client | Thread pool (4 workers) |
|---|---|---|---|
| Normal: requests/sec | 23,010 | 11,048 | **15,925** |
| 3 silent clients: requests/sec | 323 | 13,629 | **18,465** |
| 3 silent clients: slowest request | 15,236 ms | 9 ms | **5 ms** |
| Failed requests | 0 | 0 | 0 |



## Findings
- **Fast clients:** the iterative server is fastest, because the thread pool adds synchronization overhead (locking, notifying, context switches) and the work per request is tiny.
- **Slow clients:** just 3 silent clients dropped the iterative server from 23,010 to 323 req/s, because each one blocks the whole server until the 5-second timeout. The thread pool stayed at ~18,000 req/s (**57× faster**), because a slow client only blocks its own worker.
- **Thread pool vs thread per client:** the pool was 35–44% faster, since it reuses 4 threads instead of creating one per request, and its fixed size prevents thread explosion under load.