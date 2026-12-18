# Graph Report - qdock  (2026-12-18)

## Corpus Check
- 11 files · ~16,275 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 4 file(s) not represented in the graph (top: (none) 3, .hlsl 1)

## Summary
- 378 nodes · 824 edges · 10 communities (9 shown, 1 thin omitted)
- Extraction: 93% EXTRACTED · 7% INFERRED · 0% AMBIGUOUS · INFERRED: 58 edges (avg confidence: 0.69)
- Token cost: 0 input · 0 output

## Community Hubs (Navigation)
- dock.rs
- main.rs
- Bar
- qdock
- graphics.rs
- calendar.rs
- Ui
- Menu
- hardware.rs
- qDock

## God Nodes (most connected - your core abstractions)
1. `Ui` - 31 edges
2. `Tray` - 26 edges
3. `Bar` - 19 edges
4. `Dib` - 18 edges
5. `Hardware` - 18 edges
6. `Glass` - 17 edges
7. `Dock` - 16 edges
8. `Calendar` - 13 edges
9. `find()` - 13 edges
10. `Hit` - 12 edges

## Surprising Connections (you probably didn't know these)
- `App` --references--> `Spring`  [INFERRED]
  src/dock.rs → src/main.rs
- `Dock` --references--> `Atlas`  [INFERRED]
  src/dock.rs → src/graphics.rs
- `Dock` --references--> `Frame`  [INFERRED]
  src/dock.rs → src/graphics.rs
- `Dock` --references--> `Spring`  [INFERRED]
  src/dock.rs → src/main.rs
- `Bar` --references--> `Calendar`  [INFERRED]
  src/bar.rs → src/calendar.rs

## Import Cycles
- None detected.

## Communities (10 total, 1 thin omitted)

### Community 0 - "dock.rs"
Cohesion: 0.11
Nodes (15): App, bounds(), covers(), decode(), Dock, encode(), inspect(), intersects() (+7 more)

### Community 1 - "main.rs"
Cohesion: 0.07
Nodes (32): Clip, clip(), hide(), main(), position(), proxy(), run(), BAR (+24 more)

### Community 2 - "Bar"
Cohesion: 0.11
Nodes (13): Bar, CARD, CLOCK, control(), controls(), fixed_strip(), Hit, MID (+5 more)

### Community 4 - "graphics.rs"
Cohesion: 0.06
Nodes (16): Atlas, compile(), Dib, Frame, Glass, icon_pixels(), info(), Layout (+8 more)

### Community 5 - "calendar.rs"
Cohesion: 0.12
Nodes (14): Calendar, center(), Date, GENITIVE, hit(), lens_follows_dates_and_clicks_follow_the_moving_rows(), month_boundaries_and_monday_first(), MONTHS (+6 more)

### Community 6 - "Ui"
Cohesion: 0.05
Nodes (15): Ui, down(), clip(), collect(), elements(), Entry, images(), invoke() (+7 more)

### Community 7 - "Menu"
Cohesion: 0.14
Nodes (3): Menu, procedure(), wheel()

### Community 8 - "hardware.rs"
Cohesion: 0.07
Nodes (4): device_name(), endpoint(), Hardware, select_device()

### Community 18 - "qDock"
Cohesion: 0.25
Nodes (7): Alpha limitations, Build and run, Controls, How to exit safely, License, qDock, Source layout

## Knowledge Gaps
- **1 isolated node(s):** `qdock`
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 114 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **1 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `Ui` connect `Ui` to `Bar`, `graphics.rs`, `calendar.rs`?**
  _High betweenness centrality (0.152) - this node is a cross-community bridge._
- **Are the 13 inferred relationships involving `Ui` (e.g. with `Bar` and `controls()`) actually correct?**
  _`Ui` has 13 INFERRED edges - model-reasoned connections that need verification._
- **What connects `qdock` to the rest of the system?**
  _1 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `dock.rs` be split into smaller, more focused modules?**
  _Cohesion score 0.1073170731707317 - nodes in this community are weakly interconnected._
- **Why does `Bar` connect `Bar` to `graphics.rs`, `calendar.rs`, `Ui`?**
  _High betweenness centrality (0.084) - this node is a cross-community bridge._
- **Are the 2 inferred relationships involving `Tray` (e.g. with `Lens` and `Spring`) actually correct?**
  _`Tray` has 2 INFERRED edges - model-reasoned connections that need verification._
- **Should `main.rs` be split into smaller, more focused modules?**
  _Cohesion score 0.06721311475409836 - nodes in this community are weakly interconnected._