# Lazy colour experiments through A179T

All numbers below are user PCSX2 DEMO1 LAZY DETAIL screenshots at view 100,
FOV 90, three runs of 969 frames each. Values are per sampled frame except FPS.
These builds retain Software depth and a guarded Software fallback. They do not
represent full retirement of Software rendering.

| Build | Combined FPS | Queue ms | Ordinary raster ms | Surfaces queued | Capacity rejects | Pixels skipped |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| A174B, 16-pixel guard, full blocks | 13.36 | 0.969 | 7.313 | 16.708 | 0.673 | 50017.561 |
| A175E, 4-pixel guard, partial blocks | 13.14 | 1.010 | 8.473 | 19.416 | 13.052 | 48748.291 |
| A176V, A175E plus value admission | 13.19 | 1.098 | 8.034 | 8.940 | 0.054 | 49587.168 |
| A177F, A176V plus full blocks only | 13.23 | 1.095 | 7.871 | 8.940 | 0.054 | 40937.266 |
| A178N, A175E plus full blocks only | 13.20 | 1.009 | 8.198 | 19.416 | 13.052 | 36969.950 |
| A179T, A177F with 128/16 admission | 13.20 | 1.163 | 7.887 | 13.941 | 2.116 | 41566.230 |

A174B is the fastest measured variant, about 0.13 FPS faster than the best
4-pixel-guard variant, A177F. A175E was visually checked by the user with no
reported defects; benchmark screenshots of the later variants do not prove
visual correctness. A177F and A178N isolate partial-block skipping and value
admission respectively. A179T shows that lowering the admission threshold
increases queue cost enough to erase the small gain in omitted pixels. Stop
threshold tuning on these results. Use A174B as the performance reference and
keep later variants available for focused visual or implementation comparisons.
