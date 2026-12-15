# Public backlog review — 2026-12-14

The repository had 60 open issues at the start of this review. The review grouped their scopes and checked the current main-branch code where needed. Open status alone does not establish that all acceptance criteria remain unmet. Confirm each issue against merged code and its required evidence before closing it.

| Area | Existing issues |
| --- | --- |
| Engine and platform | #66, #67, #68, #77, #119, #122, #125, #127 |
| Independent renderer | #85, #86, #87, #88, #106, #107, #109, #111, #113, #114, #117, #120, #131 |
| Runtime and measurement | #89, #90, #92, #108, #112, #115, #116, #118 |
| Security, privacy and release | #75, #76, #91, #93, #95, #96, #101, #102, #123, #124, #126, #128 |
| UI, accessibility and localization | #69, #70, #71, #72, #73, #74, #94, #97, #98, #103, #104, #105, #129, #132 |
| Community and distribution | #78, #99, #100, #110, #130 |

## Priorities

Existing security and lifecycle work, including #91, #93, #95, #122 and #125, should be qualified against the relevant platform. Renderer parser, layout and painting issues are closely related, but their acceptance criteria cover distinct contracts. Check integrated evidence before opening follow-up work. Localization foundation and surface adoption have separate criteria in #70 through #74.

This documentation change addresses the guidance requested in #130. Its reporting and enforcement path still needs maintainer review. Other issue states were left unchanged.

## New work

#146 records a local-sync cursor contract gap. The current timestamp-only interface uses a strict comparison, and multiple records can share a timestamp. The issue asks for a deterministic incremental contract and restart tests. The V2 work identified additional bounded follow-ups in #150–#156 for HTML tree comparisons, bidirectional shaping, promise rejections, document IPC, image fuzzing, expanded-string layout and permission accessibility. These complement the existing issues and do not imply that the experimental features are production-ready. The backlog was not inflated to reach a target count.
