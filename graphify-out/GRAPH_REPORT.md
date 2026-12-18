# Graph Report - qdock  (2026-12-18)

## Corpus Check
- 13 files · ~22,521 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 4 file(s) not represented in the graph (top: (none) 3, .hlsl 1)

## Summary
- 476 nodes · 1079 edges · 14 communities (12 shown, 2 thin omitted)
- Extraction: 92% EXTRACTED · 8% INFERRED · 0% AMBIGUOUS · INFERRED: 83 edges (avg confidence: 0.72)
- Token cost: 0 input · 0 output

## Community Hubs (Navigation)
- dock.rs
- main.rs
- Bar
- qdock
- graphics.rs
- calendar.rs
- Ui
- settings.rs
- hardware.rs
- schema.rs
- current
- procedure
- Prefs
- qDock

## God Nodes (most connected - your core abstractions)
1. `Ui` - 33 edges
2. `Tray` - 26 edges
3. `current()` - 22 edges
4. `Bar` - 20 edges
5. `Dib` - 18 edges
6. `Hardware` - 18 edges
7. `Glass` - 17 edges
8. `Dock` - 16 edges
9. `procedure()` - 14 edges
10. `Hit` - 13 edges

## Surprising Connections (you probably didn't know these)
- `Bar` --references--> `Calendar`  [INFERRED]
  src/bar.rs → src/calendar.rs
- `Bar` --references--> `Contrast`  [INFERRED]
  src/bar.rs → src/graphics.rs
- `Bar` --references--> `Frame`  [INFERRED]
  src/bar.rs → src/graphics.rs
- `Bar` --references--> `Layout`  [INFERRED]
  src/bar.rs → src/graphics.rs
- `Bar` --references--> `Ui`  [INFERRED]
  src/bar.rs → src/graphics.rs

## Import Cycles
- 1-file cycle: `src/settings/schema.rs -> src/settings/schema.rs`

## Communities (14 total, 2 thin omitted)

### Community 0 - "dock.rs"
Cohesion: 0.09
Nodes (18): App, bounds(), covers(), decode(), Dock, encode(), inspect(), intersects() (+10 more)

### Community 1 - "main.rs"
Cohesion: 0.05
Nodes (35): Clip, clip(), hide(), main(), proxy(), run(), BAR, bar_height() (+27 more)

### Community 2 - "Bar"
Cohesion: 0.11
Nodes (15): Bar, CARD, CLOCK, control(), controls(), fixed_strip(), glass_gaps_are_transparent_to_clicks(), Hit (+7 more)

### Community 4 - "graphics.rs"
Cohesion: 0.06
Nodes (29): Atlas, calendar_ink_ignores_a_single_marginal_change_but_recovers(), clock_ink_returns_after_a_window_leaves(), compile(), Contrast, contrast_tracks_each_group_independently(), Dib, Frame (+21 more)

### Community 5 - "calendar.rs"
Cohesion: 0.11
Nodes (16): Calendar, center(), Date, GENITIVE, hit(), lens_follows_dates_and_clicks_follow_the_moving_rows(), month_boundaries_and_monday_first(), MONTHS (+8 more)

### Community 6 - "Ui"
Cohesion: 0.06
Nodes (18): Ui, down(), clip(), collect(), elements(), Entry, Icon, images() (+10 more)

### Community 7 - "settings.rs"
Cohesion: 0.09
Nodes (17): ACTIONS, ALL, CANCEL, contains(), EXPORT, GAP, HEIGHT, IMPORT (+9 more)

### Community 8 - "hardware.rs"
Cohesion: 0.07
Nodes (4): device_name(), endpoint(), Hardware, select_device()

### Community 9 - "schema.rs"
Cohesion: 0.22
Nodes (13): HUES, INK, Kind, Choice, Color, Range, options!, Page (+5 more)

### Community 10 - "current"
Cohesion: 0.23
Nodes (9): scale(), action(), create(), current(), export_and_import_keep_the_preview_separate(), file_dialog(), import(), keyboard_preview_reset_and_cancel() (+1 more)

### Community 11 - "procedure"
Cohesion: 0.29
Nodes (7): Editor, editor_hit_testing_and_limits(), nav_y(), paint(), pointer_value(), procedure(), set_value()

### Community 18 - "qDock"
Cohesion: 0.22
Nodes (8): Alpha limitations, Appearance, Build and run, Controls, How to exit safely, License, qDock, Source layout

## Knowledge Gaps
- **4 isolated node(s):** `Range`, `Choice`, `Color`, `qdock`
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 143 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **2 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `Ui` connect `Ui` to `Bar`, `procedure`, `graphics.rs`, `calendar.rs`?**
  _High betweenness centrality (0.126) - this node is a cross-community bridge._
- **Are the 14 inferred relationships involving `Ui` (e.g. with `Bar` and `controls()`) actually correct?**
  _`Ui` has 14 INFERRED edges - model-reasoned connections that need verification._
- **What connects `Range`, `Choice`, `Color` to the rest of the system?**
  _4 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `dock.rs` be split into smaller, more focused modules?**
  _Cohesion score 0.08843537414965986 - nodes in this community are weakly interconnected._
- **Why does `current()` connect `current` to `dock.rs`, `main.rs`, `graphics.rs`, `calendar.rs`, `Ui`, `settings.rs`, `procedure`, `Prefs`?**
  _High betweenness centrality (0.064) - this node is a cross-community bridge._
- **Are the 2 inferred relationships involving `Tray` (e.g. with `Lens` and `Spring`) actually correct?**
  _`Tray` has 2 INFERRED edges - model-reasoned connections that need verification._
- **Should `main.rs` be split into smaller, more focused modules?**
  _Cohesion score 0.051251956181533644 - nodes in this community are weakly interconnected._